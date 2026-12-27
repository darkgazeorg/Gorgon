# ECS Example

A console walkthrough of the entity component system in `Gorgon::Gaming::ECS`. No window is opened.

## What This Example Demonstrates

1. **Entities**: `World::CreateEntity`, deferred destruction with `RemoveEntity` / `FlushEntities`, and how generations invalidate old handles.
2. **Components**: attaching plain structs with `AddComponent` and reading them with `GetComponent`.
3. **Systems**: iterating over the entities that have a set of components with `World::Each`.
4. **Scripts**: adding behavior by deriving from `Script<T>` and declaring the `active`, `frame`, `render` and `destroyed` hooks.
5. **Pools**: accessing the `Pool` and `ScriptPool` that store the components and scripts.

See `Basics/Gaming` for a graphical example using `Gaming::Scene` and the ready-made components.

## How to Run

From the repository root:

```sh
cmake --preset Maintainer
cmake --build build/Maintainer --config Debug --target ECSExample
./Examples/Basics/ECS/Bin/ECSExample
```
