# Scene Basics Example

A step-by-step introduction to Gorgon's scene system (`SceneManager`, `UIScene`, `Scene`, `SimpleScene`, and multi-scene overlays).

## What This Example Demonstrates

1. **Main Menu (`UIScene`)** — UI-only entry screen using a fullscreen `Widgets::Panel`, `UI::Organizers::Flow`, and `AllowAll` focus.
2. **Resource Setup in `first_activation()`** — Creating and preparing `Graphics::Bitmap` assets (background & ball) only once when the scene is first activated.
3. **Frame Simulation (`doframe`)** — Moving and bouncing a ball inside the window bounds using `delta` time.
4. **Rendering (`render`)** — Drawing the background bitmap, ball, and live HUD text onto `graphics`.
5. **Overlay Menu (`RegisterUnderlyingScene`)** — Displaying a semi-transparent pause menu (`UIScene`) over the frozen game scene, blocking mouse clicks from passing through, and resuming or returning to the main menu.
6. **Scene Switching (`SwitchScene`)** — Transitioning cleanly between `SCENE_MENU`, `SCENE_GAME`, and `SCENE_PAUSE`.
7. **Shortcuts & RGB Lighting** — Scene-scoped `Input::Shortcuts` with RGB action key colors (plus `Devices::RGB` key group lighting when `GORGON_RGB_SUPPORT` is enabled).

## Controls

| Screen | Key / Action | Effect |
|---|---|---|
| Main Menu | `Enter` / Click **Start** | Switch to Game Scene |
| Main Menu | `Esc` / Click **Quit** | Quit application |
| Game Scene | `Space` | Toggle ball speed (Normal / Fast) |
| Game Scene | `P` or `Esc` | Open Pause Overlay over Game Scene |
| Game Scene | Click in window | Teleport ball to click position |
| Pause Overlay | `Esc` / Click **Resume** | Return to Game Scene |
| Pause Overlay | `M` / Click **Main Menu** | Return to Main Menu |
