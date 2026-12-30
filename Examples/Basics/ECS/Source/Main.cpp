/**
 * @file Main.cpp
 * @brief Console example for the entity component system in Gorgon::Gaming::ECS.
 *
 * Nothing is drawn, every step prints what happens in the world:
 *   Step 1. Entities:   create, destroy and detect outdated handles
 *   Step 2. Components: attach plain structs to entities
 *   Step 3. Systems:    iterate over entities using World::Each
 *   Step 4. Scripts:    attach behavior to entities
 *   Step 5. Pools:      reach the storage behind the world
 *
 * See Basics/Gaming for a graphical example that uses the ready-made components.
 */

#include <Gorgon/Main.h>
#include <Gorgon/Gaming/Scene.h>
#include <Gorgon/Gaming/Object.h>
#include <Gorgon/Gaming/ECS.h>

#include <iostream>
#include <string>

using namespace Gorgon;
using Gaming::ECS::Entity;
using Gaming::ECS::Script;
using Gaming::ECS::ScriptStage;
using Gaming::ECS::World;


// ============================================================================
// Components are plain data. Any movable type can be a component.
// ============================================================================
struct Position {
    float x = 0, y = 0;
};

struct Velocity {
    float x = 0, y = 0;
};

struct Health {
    int value = 100;
};

struct Name {
    std::string value;
};


// ============================================================================
// Scripts contain behavior. Hooks are found by their name, they are not virtual:
// do not mark them as override and watch out for typos.
// ============================================================================
class Poison : public Script<Poison> {
public:
    using Script::Script;

    // Called once, at the end of the frame that the script is added
    void active() {
        std::cout << "    " << name() << " is poisoned" << std::endl;
    }

    // Called every frame
    void frame(unsigned int delta) {
        auto *health = object.GetComponent<Health>();
        if(!health) return;

        health->value -= int(delta * damagePerSecond / 1000);
        std::cout << "    " << name() << " has " << health->value << " health left" << std::endl;

        // The object will be destroyed at the end of the frame
        if(health->value <= 0) object.Destroy();
    }

    // Components can still be accessed here
    void destroyed() {
        std::cout << "    " << name() << " is gone" << std::endl;
    }

    int damagePerSecond = 400;

private:
    std::string name() {
        auto *n = object.GetComponent<Name>();
        return n ? n->value : "Unnamed";
    }
};


void Title(const std::string &title) {
    std::cout << std::endl << "== " << title << " ==" << std::endl;
}

void Entities(World &world) {
    Title("Step 1: Entities");

    Entity first = world.CreateEntity();
    std::cout << "Created entity " << first.id << ", generation " << first.generation << std::endl;

    // Entities are not destroyed immediately, it is safe to do this anywhere in a frame.
    world.RemoveEntity(first);
    std::cout << "Marked: alive = " << world.Has(first) << ", destroying = " << world.IsDestroying(first) << std::endl;

    // Normally called by World::Step at the end of the frame
    world.FlushEntities();
    std::cout << "Flushed: alive = " << world.Has(first) << std::endl;

    // Ids are recycled but the generation is different, therefore the old handle stays invalid.
    Entity second = world.CreateEntity();
    std::cout << "Created entity " << second.id << ", generation " << second.generation
              << ", old handle is alive = " << world.Has(first) << std::endl;

    world.RemoveEntity(second);
    world.FlushEntities();
}

void Components(World &world) {
    Title("Step 2: Components");

    Entity ship = world.CreateEntity();
    world.AddComponent(ship, Name{"Ship"});
    world.AddComponent(ship, Position{0, 0});
    world.AddComponent(ship, Velocity{10, 5});

    Entity rock = world.CreateEntity();
    world.AddComponent(rock, Name{"Rock"});
    world.AddComponent(rock, Position{50, 50});

    // Pointers should not be stored, adding or removing components can move them.
    if(auto *velocity = world.GetComponent<Velocity>(ship))
        std::cout << "Ship moves " << velocity->x << ", " << velocity->y << " per second" << std::endl;

    // nullptr if the entity does not have the component
    std::cout << "Rock has velocity = " << (world.GetComponent<Velocity>(rock) != nullptr) << std::endl;
}

void Systems(World &world) {
    Title("Step 3: Systems");

    // Visits only the entities that have both. Rock does not have a velocity.
    const float seconds = 2;
    world.Each<Position, Velocity>([&](Position &p, Velocity &v) {
        p.x += v.x * seconds;
        p.y += v.y * seconds;
    });

    // The entity can be requested as the first parameter
    world.Each<Name, Position>([](const Entity &e, Name &name, Position &p) {
        std::cout << "Entity " << e.id << " " << name.value << " is at " << p.x << ", " << p.y << std::endl;
    });
}

void Scripts(Gaming::Scene &scene) {
    Title("Step 4: Scripts");

    // Object is an easy to use handle that keeps the scene along with the entity.
    Gaming::Object goblin(&scene);
    goblin.AddComponent(Name{"Goblin"});
    goblin.AddComponent(Health{});
    goblin.AddScript<Poison>();

    // A scene that is run by a SceneManager does this automatically.
    World &world = scene.GetWorld();
    const unsigned delta = 100;
    for(int frame = 0; frame < 5; frame++) {
        std::cout << "  Frame " << frame << std::endl;

        world.RunScriptStage(ScriptStage::FRAME, delta);
        world.Step(delta); // activates new scripts, destroys marked entities
        world.RunScriptStage(ScriptStage::RENDER);
    }

    // It is safe to use the handle of a destroyed object
    std::cout << "Goblin has health = " << goblin.HasComponent<Health>() << std::endl;
}

void Pools(World &world) {
    Title("Step 5: Pools");

    // Components of a type are stored next to each other. nullptr if the type is never used.
    std::cout << "Positions: " << world.GetPool<Position>()->size() << std::endl;
    std::cout << "Velocities: " << world.GetPool<Velocity>()->size() << std::endl;
    std::cout << "Healths: " << world.GetPool<Health>()->size() << std::endl;
    std::cout << "Running poisons: " << world.scripts.GetPool<Poison>()->dense.size() << std::endl;
}

int main() {
    Gorgon::Initialize("ECSExample");
    std::cout << std::boolalpha;

    // The world lives in a scene. We do not need a window, so the scene has no manager.
    Gaming::Scene scene;

    Entities(scene.GetWorld());
    Components(scene.GetWorld());
    Systems(scene.GetWorld());
    Scripts(scene);
    Pools(scene.GetWorld());

    return 0;
}
