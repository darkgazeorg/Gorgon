#include <Gorgon/Main.h>
#include <Gorgon/Gaming/Scene.h>
#include <Gorgon/Gaming/Object.h>
#include <Gorgon/Gaming/ECS.h>

#include <catch2/catch_test_macros.hpp>

#include <memory>
#include <set>
#include <string>
#include <vector>

using namespace Gorgon;
using namespace Gorgon::Gaming::ECS;

namespace {

    struct Position {
        int x = 0, y = 0;
    };

    struct Velocity {
        int x = 0, y = 0;
    };

    struct Name {
        std::string value;
    };

    // Components are only required to be movable.
    struct MoveOnly {
        std::unique_ptr<int> value;
    };

    // Never added to a world, its pool should not exist.
    struct Unused { };

    void EnsureInitialized() {
        static bool initialized = false;
        if(!initialized) {
            Initialize("UnittestgamingECS");
            initialized = true;
        }
    }

    // ECS does not need a window or a scene manager, only a scene to pass to the scripts.
    struct Fixture {
        Fixture() {
            EnsureInitialized();
            scene = std::make_unique<Gaming::Scene>();
        }

        World &world() {
            return scene->GetWorld();
        }

        std::unique_ptr<Gaming::Scene> scene;
    };

    // Hooks append to this list so that their order can be checked.
    std::vector<std::string> calls;

    class Recorder : public Script<Recorder> {
    public:
        using Script::Script;

        void active() { calls.push_back("active"); }
        void frame(unsigned int dt) { calls.push_back("frame " + std::to_string(dt)); }
        void render() { calls.push_back("render"); }
        void destroyed() {
            auto *name = object.GetComponent<Name>();
            calls.push_back("destroyed " + (name ? name->value : std::string("?")));
        }
    };

    // Does not declare any hooks, empty ones in the base should be used.
    class NoHooks : public Script<NoHooks> {
    public:
        using Script::Script;
        int value = 0;
    };

    // Adds another script type while being activated.
    class Spawner : public Script<Spawner> {
    public:
        using Script::Script;
        void active() { object.AddScript<Recorder>(); }
    };

    Entity chained;

    // Destroys another entity while being destroyed.
    class ChainDestroy : public Script<ChainDestroy> {
    public:
        using Script::Script;
        void destroyed() { scene.GetWorld().RemoveEntity(chained); }
    };

    // Destroys its own object after the given number of frames.
    class Lifetime : public Script<Lifetime> {
    public:
        using Script::Script;
        int left = 2;
        void frame(unsigned int) {
            if(--left == 0) object.Destroy();
        }
    };
}

TEST_CASE("Entity allocator", "[Gaming][ECS]") {
    EntityAllocator allocator;

    SECTION("creates sequential ids") {
        for(uint32_t i = 0; i < 4; i++) {
            Entity e = allocator.Create();
            REQUIRE(e.id == i);
            REQUIRE(e.generation == 0);
            REQUIRE(allocator.isValid(e));
        }
    }

    SECTION("ids are recycled with a new generation") {
        Entity a = allocator.Create();
        Entity b = allocator.Create();

        allocator.Remove(a);
        REQUIRE_FALSE(allocator.isValid(a));
        REQUIRE(allocator.isValid(b));

        Entity c = allocator.Create();
        REQUIRE(c.id == a.id);
        REQUIRE(c.generation == a.generation + 1);
        REQUIRE(allocator.isValid(c));
        REQUIRE_FALSE(allocator.isValid(a));
    }

    SECTION("removing an outdated handle does nothing") {
        Entity a = allocator.Create();
        allocator.Remove(a);
        Entity b = allocator.Create();

        allocator.Remove(a);
        REQUIRE(allocator.isValid(b));

        // if the id was freed twice, both of these would have the same id
        allocator.Remove(b);
        allocator.Remove(b);
        REQUIRE(allocator.Create().id != allocator.Create().id);
    }

    SECTION("unknown ids are invalid") {
        REQUIRE_FALSE(allocator.isValid(Entity{0, 0}));
        allocator.Create();
        REQUIRE_FALSE(allocator.isValid(Entity{1, 0}));
        REQUIRE_FALSE(allocator.isValid(Entity{0, 1}));
    }

    SECTION("Get returns the current owner") {
        Entity a = allocator.Create();
        allocator.Remove(a);
        Entity b = allocator.Create();

        REQUIRE(allocator.Get(b.id).id == b.id);
        REQUIRE(allocator.Get(b.id).generation == b.generation);
    }
}

TEST_CASE("Component pool", "[Gaming][ECS]") {
    Pool<Name> pool;
    Entity a{0, 0}, b{1, 0}, c{7, 0};

    REQUIRE(pool.size() == 0);
    REQUIRE_FALSE(pool.Has(a));
    REQUIRE(pool.Get(a) == nullptr);

    pool.Add(a, Name{"a"});
    const Name named{"b"};
    pool.Add(b, named);
    pool.Add(c, Name{"c"});

    REQUIRE(pool.size() == 3);
    REQUIRE(pool.Get(a)->value == "a");
    REQUIRE(pool.Get(b)->value == "b");
    REQUIRE(pool.Get(c)->value == "c");
    REQUIRE(named.value == "b");

    // ids between existing ones are not in the pool
    REQUIRE_FALSE(pool.Has(Entity{5, 0}));
    REQUIRE_FALSE(pool.Has(Entity{100, 0}));

    SECTION("adding twice throws and keeps the original") {
        REQUIRE_THROWS_AS(pool.Add(a, Name{"x"}), std::runtime_error);
        REQUIRE_THROWS_AS(pool.Add(a, named), std::runtime_error);
        REQUIRE(pool.size() == 3);
        REQUIRE(pool.Get(a)->value == "a");
    }

    SECTION("removing keeps the storage dense") {
        pool.Remove(a);

        REQUIRE(pool.size() == 2);
        REQUIRE_FALSE(pool.Has(a));
        REQUIRE(pool.Get(b)->value == "b");
        REQUIRE(pool.Get(c)->value == "c");

        // internal arrays should stay consistent
        REQUIRE(pool.dense.size() == pool.ownerIds.size());
        for(size_t i = 0; i < pool.ownerIds.size(); i++)
            REQUIRE(pool.sparse[pool.ownerIds[i]] == i);
    }

    SECTION("removing the last and the only component") {
        pool.Remove(c);
        pool.Remove(b);
        pool.Remove(a);
        REQUIRE(pool.size() == 0);

        pool.Add(b, Name{"again"});
        REQUIRE(pool.Get(b)->value == "again");
    }

    SECTION("removing a missing component does nothing") {
        pool.Remove(Entity{5, 0});
        pool.Remove(Entity{100, 0});
        REQUIRE(pool.size() == 3);
    }

    SECTION("can be used through its type independent base") {
        BasePool &base = pool;
        base.Remove(b);
        REQUIRE(base.size() == 2);
        REQUIRE_FALSE(pool.Has(b));
    }
}

TEST_CASE("Component pool supports move only types", "[Gaming][ECS]") {
    Pool<MoveOnly> pool;

    for(uint32_t i = 0; i < 20; i++)
        pool.Add(Entity{i, 0}, MoveOnly{std::make_unique<int>(int(i))});

    pool.Remove(Entity{3, 0});

    REQUIRE(pool.size() == 19);
    REQUIRE(*pool.Get(Entity{19, 0})->value == 19);
    REQUIRE(*pool.Get(Entity{4, 0})->value == 4);
}

TEST_CASE("Component type ids", "[Gaming][ECS]") {
    REQUIRE(TypeId<Position>() == TypeId<Position>());
    REQUIRE(TypeId<Position>() != TypeId<Velocity>());
}

TEST_CASE("World entities", "[Gaming][ECS]") {
    Fixture f;
    auto &world = f.world();

    Entity e = world.CreateEntity();
    REQUIRE(world.Has(e));
    REQUIRE_FALSE(world.IsDestroying(e));

    SECTION("destruction is deferred") {
        world.AddComponent(e, Position{1, 2});
        world.RemoveEntity(e);

        REQUIRE(world.IsDestroying(e));
        REQUIRE(world.Has(e));
        REQUIRE(world.GetComponent<Position>(e) != nullptr);

        world.FlushEntities();

        REQUIRE_FALSE(world.IsDestroying(e));
        REQUIRE_FALSE(world.Has(e));
        REQUIRE(world.GetComponent<Position>(e) == nullptr);
        REQUIRE(world.GetPool<Position>()->size() == 0);
    }

    SECTION("Step destroys the marked entities") {
        world.RemoveEntity(e);
        world.Step(16);
        REQUIRE_FALSE(world.Has(e));
    }

    SECTION("removing twice frees the id only once") {
        world.RemoveEntity(e);
        world.RemoveEntity(e);
        world.FlushEntities();

        Entity a = world.CreateEntity();
        Entity b = world.CreateEntity();
        REQUIRE(a.id != b.id);
    }

    SECTION("reused id does not inherit components") {
        world.AddComponent(e, Position{1, 2});
        world.RemoveEntity(e);
        world.FlushEntities();

        Entity next = world.CreateEntity();
        REQUIRE(next.id == e.id);
        REQUIRE(world.GetComponent<Position>(next) == nullptr);

        // outdated handle cannot reach the components of the new owner
        world.AddComponent(next, Position{3, 4});
        REQUIRE(world.GetComponent<Position>(e) == nullptr);
        world.RemoveEntity(e);
        world.FlushEntities();
        REQUIRE(world.Has(next));
        REQUIRE(world.GetComponent<Position>(next)->x == 3);
    }
}

TEST_CASE("World components", "[Gaming][ECS]") {
    Fixture f;
    auto &world = f.world();
    Entity e = world.CreateEntity();

    SECTION("add and modify") {
        const Position p{1, 2};
        world.AddComponent(e, p);
        world.AddComponent(e, MoveOnly{std::make_unique<int>(5)});

        REQUIRE(world.GetComponent<Position>(e)->y == 2);
        world.GetComponent<Position>(e)->y = 10;
        REQUIRE(world.GetComponent<Position>(e)->y == 10);
        REQUIRE(*world.GetComponent<MoveOnly>(e)->value == 5);
        REQUIRE(world.GetComponent<Velocity>(e) == nullptr);
    }

    SECTION("variables are copied") {
        Position p{1, 2};
        world.AddComponent(e, p);
        p.x = 5;
        REQUIRE(world.GetComponent<Position>(e)->x == 1);
    }

    SECTION("adding twice throws") {
        world.AddComponent(e, Position{1, 2});
        REQUIRE_THROWS_AS(world.AddComponent(e, Position{3, 4}), std::runtime_error);
        REQUIRE(world.GetComponent<Position>(e)->x == 1);
    }

    SECTION("adding to a dead entity is ignored") {
        world.RemoveEntity(e);
        world.FlushEntities();
        REQUIRE_NOTHROW(world.AddComponent(e, Position{1, 2}));
        REQUIRE(world.GetPool<Position>() == nullptr);
    }

    SECTION("pools are created on demand") {
        REQUIRE(world.GetPool<Unused>() == nullptr);

        world.RegisterPool<Velocity>();
        auto *pool = world.GetPool<Velocity>();
        REQUIRE(pool != nullptr);

        // registering again keeps the pool
        world.AddComponent(e, Velocity{1, 1});
        world.RegisterPool<Velocity>();
        REQUIRE(world.GetPool<Velocity>() == pool);
        REQUIRE(pool->size() == 1);
    }

    SECTION("worlds do not share components") {
        Fixture other;
        world.AddComponent(e, Position{1, 2});
        Entity o = other.world().CreateEntity();

        REQUIRE(o.id == e.id);
        REQUIRE(other.world().GetComponent<Position>(o) == nullptr);
    }
}

TEST_CASE("World iteration", "[Gaming][ECS]") {
    Fixture f;
    auto &world = f.world();

    std::vector<Entity> entities;
    for(int i = 0; i < 6; i++) {
        entities.push_back(world.CreateEntity());
        world.AddComponent(entities.back(), Position{i, 0});
        if(i % 2 == 0) world.AddComponent(entities.back(), Velocity{10, i});
    }

    SECTION("visits every owner of a component") {
        int count = 0;
        world.Each<Position>([&](Position &) { count++; });
        REQUIRE(count == 6);
    }

    SECTION("visits only the entities with all components") {
        std::set<uint32_t> visited;
        world.Each<Position, Velocity>([&](const Entity &e, Position &p, Velocity &v) {
            REQUIRE(world.Has(e));
            REQUIRE(p.x == v.y);
            visited.insert(e.id);
        });
        REQUIRE(visited == std::set<uint32_t>{entities[0].id, entities[2].id, entities[4].id});
    }

    SECTION("order of the components does not matter") {
        int count = 0;
        world.Each<Velocity, Position>([&](Velocity &, Position &) { count++; });
        REQUIRE(count == 3);
    }

    SECTION("components are passed by reference") {
        world.Each<Position, Velocity>([](Position &p, Velocity &v) { p.x += v.x; });
        REQUIRE(world.GetComponent<Position>(entities[4])->x == 14);
        REQUIRE(world.GetComponent<Position>(entities[5])->x == 5);
    }

    SECTION("nothing is visited if a component is never used") {
        world.Each<Position, Unused>([](Position &, Unused &) { FAIL("Should not be called"); });
    }

    SECTION("entities can be created and marked for destruction while iterating") {
        int count = 0;
        world.Each<Position>([&](const Entity &e, Position &) {
            world.CreateEntity();
            world.RemoveEntity(e);
            count++;
        });
        REQUIRE(count == 6);

        world.FlushEntities();
        REQUIRE(world.GetPool<Position>()->size() == 0);
        REQUIRE(world.GetPool<Velocity>()->size() == 0);
    }
}

TEST_CASE("Script lifecycle", "[Gaming][ECS]") {
    Fixture f;
    auto &world = f.world();
    calls.clear();

    Entity e = world.CreateEntity();
    world.AddComponent(e, Name{"hero"});
    world.AddScript<Recorder>(e);

    SECTION("hooks are called in order") {
        // waits for the end of the frame
        world.RunScriptStage(ScriptStage::FRAME, 5);
        REQUIRE(calls.empty());
        REQUIRE(world.GetScript<Recorder>(e) == nullptr);

        world.Step(5);
        REQUIRE(world.GetScript<Recorder>(e) != nullptr);
        world.RunScriptStage(ScriptStage::RENDER);
        world.RunScriptStage(ScriptStage::FRAME, 7);
        world.RemoveEntity(e);
        world.Step(7);

        // components are still available to destroyed
        REQUIRE(calls == std::vector<std::string>{"active", "render", "frame 7", "destroyed hero"});
        REQUIRE(world.GetScript<Recorder>(e) == nullptr);

        world.RunScriptStage(ScriptStage::FRAME, 7);
        REQUIRE(calls.size() == 4);
    }

    SECTION("only one script of each type") {
        world.AddScript<Recorder>(e);
        world.Step(0);
        world.AddScript<Recorder>(e);
        world.AddScript<NoHooks>(e);
        world.Step(0);

        REQUIRE(calls == std::vector<std::string>{"active"});
        REQUIRE(world.scripts.GetPool<Recorder>()->dense.size() == 1);
        REQUIRE(world.GetScript<NoHooks>(e) != nullptr);
    }

    SECTION("pending scripts are dropped without being activated") {
        world.RemoveEntity(e);
        world.FlushEntities();
        world.Step(0);
        REQUIRE(calls.empty());
    }
}

TEST_CASE("Scripts on invalid entities", "[Gaming][ECS]") {
    Fixture f;
    auto &world = f.world();
    calls.clear();

    Entity e = world.CreateEntity();
    world.RemoveEntity(e);
    world.AddScript<Recorder>(e); // being destroyed
    world.Step(0);
    world.AddScript<Recorder>(e); // already destroyed

    // new owner of the id should not receive the script
    Entity next = world.CreateEntity();
    REQUIRE(next.id == e.id);
    world.Step(0);

    REQUIRE(calls.empty());
    REQUIRE(world.GetScript<Recorder>(next) == nullptr);
}

TEST_CASE("Scripts modifying the world", "[Gaming][ECS]") {
    Fixture f;
    auto &world = f.world();
    calls.clear();

    SECTION("script added by active waits for the next step") {
        Entity e = world.CreateEntity();
        world.AddScript<Spawner>(e);

        world.Step(0);
        REQUIRE(calls.empty());
        world.Step(0);
        REQUIRE(calls == std::vector<std::string>{"active"});
    }

    SECTION("entity destroyed by destroyed is removed in the same flush") {
        Entity e = world.CreateEntity();
        chained = world.CreateEntity();
        world.AddScript<ChainDestroy>(e);
        world.Step(0);

        world.RemoveEntity(e);
        world.Step(0);
        REQUIRE_FALSE(world.Has(e));
        REQUIRE_FALSE(world.Has(chained));
    }

    SECTION("script destroys its own object") {
        Entity e = world.CreateEntity();
        world.AddScript<Lifetime>(e);
        world.Step(0);

        world.RunScriptStage(ScriptStage::FRAME, 1);
        world.Step(1);
        REQUIRE(world.Has(e));

        world.RunScriptStage(ScriptStage::FRAME, 1);
        world.Step(1);
        REQUIRE_FALSE(world.Has(e));
    }
}

TEST_CASE("Script pool", "[Gaming][ECS]") {
    Fixture f;
    auto &world = f.world();
    calls.clear();

    Entity a = world.CreateEntity(), b = world.CreateEntity(), c = world.CreateEntity();

    ScriptPool<NoHooks> pool(*f.scene);
    pool.Add(a);
    pool.Add(b);
    pool.Add(b);
    pool.Add(c);

    REQUIRE(pool.IsPending(b));
    REQUIRE_FALSE(pool.Has(b));
    REQUIRE(pool.pending.size() == 3);

    pool.Step();
    REQUIRE_FALSE(pool.IsPending(b));
    REQUIRE(pool.Has(b));
    REQUIRE(pool.dense.size() == 3);

    // hooks that are not declared should be callable
    for(auto stage : {ScriptStage::ACTIVE, ScriptStage::FRAME, ScriptStage::RENDER, ScriptStage::DESTROYED})
        REQUIRE_NOTHROW(pool.RunStage(stage, 1));

    // unlike components, scripts do not move when another one is removed
    NoHooks *script = pool.Get(c);
    script->value = 42;
    pool.Remove(a);

    REQUIRE(pool.Get(a) == nullptr);
    REQUIRE(pool.Get(c) == script);
    REQUIRE(pool.Get(c)->value == 42);
    REQUIRE(pool.dense.size() == 2);

    pool.Remove(a);
    REQUIRE(pool.dense.size() == 2);
}

TEST_CASE("Script manager", "[Gaming][ECS]") {
    Fixture f;
    calls.clear();

    ScriptManager manager(*f.scene);
    Entity e = f.world().CreateEntity();

    REQUIRE(manager.GetPool<Recorder>() == nullptr);
    REQUIRE(manager.Get<Recorder>(e) == nullptr);

    manager.Add<Recorder>(e);
    manager.Add<NoHooks>(e);
    REQUIRE(manager.GetPool<Recorder>() != nullptr);
    REQUIRE(manager.GetPool<NoHooks>() != nullptr);

    manager.Step();
    manager.RunStage(ScriptStage::FRAME, 3);
    REQUIRE(manager.Get<Recorder>(e) != nullptr);
    REQUIRE(manager.Get<NoHooks>(e) != nullptr);

    // removes scripts of all types
    manager.Remove(e);
    REQUIRE(manager.Get<Recorder>(e) == nullptr);
    REQUIRE(manager.Get<NoHooks>(e) == nullptr);
    REQUIRE(calls == std::vector<std::string>{"active", "frame 3", "destroyed ?"});
}
