# Gaming Example

A small coin collecting game built with the utilities in `Gorgon::Gaming`.

## What This Example Demonstrates

| Utility | Used for |
|---|---|
| `Gaming::Scene` | Owns the world, assets, input and layers. `CreateSpriteObject` and `CreateAnimatedObject` create the objects. |
| `Gaming::AssetManager` | Loading a bitmap from a file, tiles and animations from an atlas, and an animation from numbered files in a folder. |
| `Gaming::InputManager` | Held (`isKeyDown`) and one-time (`isKeyPressed`) keys. |
| `Gaming::Object` | Accessing components, adding scripts and destroying entities. |
| `ECS::Script` | `Player`, `Coin` and `Sparkle` behaviors with the `frame` and `destroyed` hooks. |
| `ECS::World` | Counting the remaining coins with `Each`. |
| `Component::Transform` | Position, scale and draw order. |
| `Component::RectangleDrawer` | Flipping and tinting images. |
| `Component::AnimationPlayer` | Switching between idle and walking clips. |
| `Component::Camera2D` | Following the player, zooming and rotating. |
| `Gaming::Camera`, `Gaming::Layer` | Converting the mouse location to the world. |

The images are generated in the `GamingExampleImages` folder next to the executable when the example starts.

See `Basics/ECS` for a step-by-step introduction to entities, components and scripts.

## Controls

| Key / Action | Effect |
|---|---|
| `W` `A` `S` `D` / Arrows | Move |
| `Space` | Add 5 coins |
| Click | Place a coin |
| `Q` / `E` | Zoom out / in |
| `Z` / `X` | Rotate the camera |
| `R` | Reset zoom and rotation |
| `Esc` | Quit |

## How to Run

From the repository root:

```sh
cmake --preset Maintainer
cmake --build build/Maintainer --config Debug --target GamingExample
./Examples/Basics/Gaming/Bin/GamingExample
```
