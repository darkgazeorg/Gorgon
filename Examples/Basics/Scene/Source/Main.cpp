/**
 * @file Main.cpp
 * @brief Step-by-step example introducing Gorgon's Scene system.
 *
 * Walkthrough of the core scene concepts:
 *   Step 1. Define SceneIDs for your screens (Main Menu, Game, Pause Overlay)
 *   Step 2. Build a Main Menu using `UIScene` (UI-only screen + Shortcuts)
 *   Step 3. Build a Game Scene using `Scene`:
 *             - Load/prepare images once in `first_activation()`
 *             - Update a bouncing ball in `doframe(delta)`
 *             - Draw the background & ball in `render()`
 *             - Use `Shortcuts` (with RGB key colors) and scene `mouse` clicks
 *   Step 4. Build a Pause Overlay using `UIScene` + `RegisterUnderlyingScene()`
 *   Step 5. Wire everything together in `SceneManager` and call `Run()`
 */

#include "Gorgon/Graphics.h"
#include "Gorgon/Graphics/Color.h"
#include <Gorgon/Main.h>
#include <Gorgon/Scene.h>
#include <Gorgon/Scene/UIScene.h>

#include <Gorgon/UI.h>
#include <Gorgon/UI/Organizers/Flow.h>
#include <Gorgon/Graphics/Bitmap.h>
#include <Gorgon/Widgets/Label.h>
#include <Gorgon/Widgets/Registry.h>
#include <Gorgon/Input/Keyboard.h>

#ifdef GORGON_RGB_SUPPORT
#include <Gorgon/Devices/RGB.h>
#endif

#include <cmath>
#include <sstream>

using namespace Gorgon;
namespace Keycodes = Input::Keyboard::Keycodes;


// To keep this example simple, all scenes are defined in this single file.
// It would be more typical to define each scene in its own .h/.cpp pair.


// ============================================================================
// Step 1: Identify your scenes with SceneID values
// ============================================================================
enum Scenes : SceneID {
    SCENE_MENU,
    SCENE_GAME,
    SCENE_PAUSE
};


// ============================================================================
// Step 2: Main Menu (UIScene)
// ============================================================================
// UIScene provides a fullscreen Widgets::Panel (`ui`), a `background` graphics
// layer, `AllowAll` focus (Tab/Enter work on buttons), and a scene-scoped
// `Shortcuts` manager with empty `doframe()`/`render()` defaults.
class MainMenuScene : public UIScene {
public:
    explicit MainMenuScene(SceneManager &manager, SceneID id) :
        UIScene(manager, id, Widgets::Registry::Panel_Regular)
    {
        // Create a flow organizer to arrange the menu items automatically
        auto &org = ui.CreateOrganizer<UI::Organizers::Flow>();

        org << UI::Percentage(100) << "Gorgon Scene Basics Example"
            << UI::Organizers::Flow::Break // Next line

            << UI::Percentage(100) << "Use Start (or press Enter) to launch the bouncing ball scene."
            << UI::Organizers::Flow::Break
            << UI::Organizers::Flow::Break
            << UI::Organizers::Flow::Break
            
            // Center the buttons
            << Graphics::TextAlignment::Center

            //Create buttons from a string and a lambda function to execute when clicked.
            << 10 << std::make_pair(std::string("Start Game (Enter)"), [this]() {
                parent->SwitchScene(SCENE_GAME);
            })

            << UI::Organizers::Flow::Break
            << 8 << std::make_pair(std::string("Quit (Esc)"), [this]() {
                parent->Quit();
            });

        // Scene-scoped shortcuts with RGB key highlight colors.
        // These automatically activate when MainMenuScene becomes active and
        // deactivate when switching to another scene.
        Shortcuts.Set(Keycodes::Enter, [this]() {
            parent->SwitchScene(SCENE_GAME);
        }, Graphics::RGBA{0, 220, 100, 255});

        Shortcuts.Set(Keycodes::Escape, [this]() {
            parent->Quit();
        }, Graphics::RGBA{220, 60, 60, 255});
    }
};


// ============================================================================
// Step 3: Game Scene (Scene)
// ============================================================================
// `Scene` gives you `graphics` (Graphics::Layer), `mouse` (Input::Layer),
// `ui` (UI::LayerAdapter with Strict focus), and `Shortcuts`.
class GameScene : public Scene {
public:
    explicit GameScene(SceneManager &manager, SceneID id) :
        Scene(manager, id)
    {
        // Clicking anywhere in the scene moves the ball to the clicked point.
        // Because `Scene` uses UI::LayerAdapter, clicks not handled by UI
        // widgets pass cleanly down to `mouse`.
        mouse.SetClick([this](Geometry::Point pt, Input::Mouse::Button) {
            ballPos = {(float)pt.X - ball.GetWidth() * 0.5f, (float)pt.Y - ball.GetHeight() * 0.5f};
        });

        // Scene-scoped shortcuts (with RGB colors for supported keyboards)
        Shortcuts.Set(Keycodes::Space, [this]() {
            fastMode = !fastMode;
        }, Graphics::RGBA{60, 180, 255, 255});

        Shortcuts.Set(Keycodes::P, [this]() {
            parent->SwitchScene(SCENE_PAUSE);
        }, Graphics::RGBA{255, 200, 40, 255});

        Shortcuts.Set(Keycodes::Escape, [this]() {
            parent->SwitchScene(SCENE_PAUSE);
        }, Graphics::RGBA{255, 120, 40, 255});
    }

    virtual bool RequiresKeyInput() const override {
        return false; // Shortcuts handle our keys without needing raw keyevent()
    }

protected:
    // Called once before the very first activate(). Create or load textures
    // and heavy resources here so switching back from Pause doesn't reload them.
    virtual void first_activation() override {
        // 1. Create a subtle tiled-style background bitmap
        auto sz = parent->GetInteriorSize();
        background.Resize(sz, Graphics::ColorMode::RGBA);
        for(int y = 0; y < sz.Height; y++) {
            for(int x = 0; x < sz.Width; x++) {
                bool checker = ((x / 32) + (y / 32)) % 2 == 0;
                Graphics::RGBA col = checker ? Graphics::RGBA{26, 34, 48, 255} : Graphics::RGBA{32, 42, 58, 255};
                background.SetRGBAAt(x, y, col);
            }
        }
        background.Prepare();

        // 2. Create a shaded circular ball bitmap
        // You can use ball.Import("filename.png") to load a PNG file instead
        // Import supports png, jpg, and bmp files.
        const int diameter = 48;
        const float radius = diameter * 0.5f;
        ball.Resize({diameter, diameter}, Graphics::ColorMode::RGBA);
        ball.Clear();
        for(int y = 0; y < diameter; y++) {
            for(int x = 0; x < diameter; x++) {
                float dx = (x + 0.5f) - radius;
                float dy = (y + 0.5f) - radius;
                float dist = std::sqrt(dx * dx + dy * dy);
                if(dist <= radius) {
                    float shade = 1.0f - (dist / radius) * 0.55f;
                    Byte r = (Byte)(240 * shade);
                    Byte g = (Byte)(120 * shade);
                    Byte b = (Byte)(50 * shade);
                    ball.SetRGBAAt(x, y, Graphics::RGBA{r, g, b, 255});
                }
            }
        }
        ball.Prepare();

        // 3. Center the ball in the scene
        ballPos = {sz.Width * 0.5f - radius, sz.Height * 0.5f - radius};
    }

    virtual void activate() override {
#ifdef GORGON_RGB_SUPPORT
        // Optional direct RGB feedback while the game scene is active
        Devices::RGB::SetKeyColor(Keycodes::Space, Graphics::RGBA{60, 180, 255, 255});
#endif
    }

    // Advance simulation by `delta` milliseconds
    virtual void doframe(unsigned int delta) override {
        // time passed in seconds
        float dt = delta / 1000.0f;
        // scale the speed if running in fast mode
        float speedScale = fastMode ? 2.0f : 1.0f;

        // Move the ball according to its velocity and the time passed
        ballPos.X += ballVel.X * speedScale * dt;
        ballPos.Y += ballVel.Y * speedScale * dt;

        // Keep the ball within the scene boundaries
        auto bounds = parent->GetInteriorSize();
        float maxX = (float)(bounds.Width - ball.GetWidth());
        float maxY = (float)(bounds.Height - ball.GetHeight());

        if(ballPos.X < 0.f) {
            ballPos.X = 0.f;
            ballVel.X = std::abs(ballVel.X);
        }
        else if(ballPos.X > maxX) {
            ballPos.X = maxX;
            ballVel.X = -std::abs(ballVel.X);
        }

        if(ballPos.Y < 0.f) {
            ballPos.Y = 0.f;
            ballVel.Y = std::abs(ballVel.Y);
        }
        else if(ballPos.Y > maxY) {
            ballPos.Y = maxY;
            ballVel.Y = -std::abs(ballVel.Y);
        }
    }

    // Render background, ball, and HUD text onto `graphics`
    virtual void render() override {
        // Layers keep their contents unless cleared, so we clear the graphics layer each frame before drawing.
        graphics.Clear();

        // Fill the entire layer with the background bitmap
        background.DrawIn(graphics);

        // Draw the ball at its current position
        ball.Draw(graphics, ballPos);

        // Get normal font from UI system
        auto printer = Widgets::Registry::Active().Printer(Graphics::NamedFont::Normal);

        // Change its color
        printer.SetColor(Graphics::Color::LightBlue);

        // Build the string to display
        std::ostringstream info;
        info << "Game Scene  |  Speed: " << (fastMode ? "FAST (2x)" : "Normal (1x)") << "\n"
             << "[Space] Toggle Speed   [P / Esc] Pause Overlay   [Click] Move Ball";

        // Display the text in the top-left corner of the scene, if you specify width,
        // of the text area, you can also center or right-align the text.  
        printer.Print(graphics, info.str(), 16, 16);
    }

private:
    Graphics::Bitmap background;
    Graphics::Bitmap ball;

    Geometry::Pointf ballPos{100.f, 100.f};
    Geometry::Pointf ballVel{220.f, 175.f};
    bool fastMode = false;
};


// ============================================================================
// Step 4: Pause Overlay Scene (UIScene + RegisterUnderlyingScene)
// ============================================================================
// Registering SCENE_GAME as an underlying scene displays its last rendered
// frame underneath this pause menu while keeping it paused and mouse-blocked.
class PauseScene : public UIScene {
public:
    explicit PauseScene(SceneManager &manager, SceneID id) :
        UIScene(manager, id, Widgets::Registry::Panel_Regular)
    {
        // Show SCENE_GAME frozen underneath (`render=false`), forwarding resizes (`resize=true`)
        RegisterUnderlyingScene(SCENE_GAME, false, true);

        // Center a compact pause menu over the game scene
        ui.Resize(UI::Percent(44, 42));
        ui.Move(UI::Percent(28, 29));

        auto &org = ui.CreateOrganizer<UI::Organizers::Flow>();
        org << UI::Percentage(100) << "Paused"
            << UI::Organizers::Flow::Break
            << UI::Percentage(100) << "The game scene is frozen underneath."
            << UI::Organizers::Flow::Break
            << 10 << std::make_pair(std::string("Resume (Esc)"), [this]() {
                parent->SwitchScene(SCENE_GAME);
            })
            << UI::Organizers::Flow::Break
            << 10 << std::make_pair(std::string("Main Menu (M)"), [this]() {
                parent->SwitchScene(SCENE_MENU);
            });

        Shortcuts.Set(Keycodes::Escape, [this]() {
            parent->SwitchScene(SCENE_GAME);
        }, Graphics::RGBA{0, 220, 100, 255});

        Shortcuts.Set(Keycodes::M, [this]() {
            parent->SwitchScene(SCENE_MENU);
        }, Graphics::RGBA{255, 160, 40, 255});
    }

protected:
    virtual void render() override {
        background.Clear();
        auto sz = background.GetCalculatedSize();
        if(sz.Width <= 0 || sz.Height <= 0)
            sz = parent->GetInteriorSize();
        // Semi-transparent dark tint over the underlying game scene
        background.Draw({0.f, 0.f, (float)sz.Width, (float)sz.Height}, Graphics::RGBAf{0.f, 0.f, 0.f, 0.45f});
    }
};


// ============================================================================
// Step 5: Initialize Gorgon, register scenes in SceneManager, and Run()
// ============================================================================
int main() {
    Gorgon::Initialize("SceneBasicsExample");

#ifdef GORGON_RGB_SUPPORT
    // Initialize RGB lighting system (safe no-op if no OpenRGB server is running)
    Devices::RGB::Initialize();
#endif

    SceneManager manager({800, 560}, "Scene Basics Example");
    UI::Initialize();

    manager.NewScene<MainMenuScene>(SCENE_MENU);
    manager.NewScene<GameScene>(SCENE_GAME);
    manager.NewScene<PauseScene>(SCENE_PAUSE);

    manager.SwitchScene(SCENE_MENU);
    manager.Run();

    return 0;
}
