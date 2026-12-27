#include "Gorgon/String.h"
#include <Gorgon/UI/Dialog.h>
#include <Gorgon/Resource/Grid.h>
#include <Gorgon/Resource/File.h>
#include <Gorgon/Enum.h>
#include <Gorgon/Graphics/Color.h>
#include <Gorgon/Input/Mouse.h>
#include <Gorgon/Types.h>
#include <Gorgon/UI/Dimension.h>
#include <Gorgon/UI/RadioControl.h>
#include <Gorgon/Widgets/Numberbox.h>
#include <Gorgon/Widgets/Registry.h>
#include <Gorgon/EntryPoint.h>
#include <Gorgon/UI/Window.h>
#include <Gorgon/UI.h>
#include <Gorgon/Containers/Grid.h>
#include <Gorgon/Containers/Grid/JSON.h>
#include <Gorgon/OS.h>
#include <Gorgon/Filesystem.h>
#include <Gorgon/Widgets/Button.h>
#include <Gorgon/Widgets/RadioButtons.h>
#include <Gorgon/Widgets/Panel.h>
#include <Gorgon/Widgets/Layerbox.h>
#include <Gorgon/Widgets/Dropdown.h>
#include <Gorgon/Widgets/Label.h>
#include <Gorgon/Input/Layer.h>

#include <chrono>
#include <iostream>
#include <string>
#include <vector>

namespace UI = Gorgon::UI;
namespace Widgets = Gorgon::Widgets;
namespace Graphics = Gorgon::Graphics;
namespace Color = Gorgon::Graphics::Color;
namespace Input = Gorgon::Input;
namespace FS = Gorgon::Filesystem;

using Gorgon::Containers::Grid;
using Gorgon::Geometry::Point;

using namespace Gorgon::UI::literals;

struct Tile {
    enum Type {
        Empty,
        Wall,
        Grass,
        Dirt,
        Water, 
    };

    Tile(Type type = Empty) : type(type) { }

    operator Type() const {
        return type;
    }

    Type type = Empty;

    bool IsEmpty() const {
        return type == Empty;
    }

    bool IsWalkable() const {
        return type == Grass || type == Dirt;
    }

    bool IsOpaque() const {
        return type == Wall;
    }

    float MoveCost() const {
        switch(type) {
            case Grass: return 1.5f;
            case Dirt: return 1.0f;
            case Water: return -1.0f;
            default: return -1.0f;
        }
    }

    Gorgon::Encoding::JSON::Value ToJSON() const;
    static Tile FromJSON(const Gorgon::Encoding::JSON::Value &val);
};

struct TileTraits : Gorgon::Containers::GridTraits<Tile, TileTraits> {
    static constexpr Gorgon::Containers::Connectivity DefaultConnectivity = Gorgon::Containers::Connectivity::Eight;
};

bool operator ==(const Tile &a, const Tile &b) {
    return a.type == b.type;
}

bool operator !=(const Tile &a, const Tile &b) {
    return !(a == b);
}

DefineEnumStringsCM(Tile, Type, {
    {Tile::Empty, "Empty"},
    {Tile::Wall, "Wall"},
    {Tile::Grass, "Grass"},
    {Tile::Dirt, "Dirt"},
    {Tile::Water, "Water"},
});

inline Gorgon::Encoding::JSON::Value Tile::ToJSON() const {
    return Gorgon::Encoding::ToValue(type);
}

inline Tile Tile::FromJSON(const Gorgon::Encoding::JSON::Value &val) {
    return Tile(Gorgon::Encoding::FromValue<Type>(val));
}

enum class Operation {
    SetTile,
    FloodFill,
    Visible,
    Cone, //same as visible but uses a 60 degree cone instead of a circle, uses `to` determine the direction of the cone.
    PathFind,
    Circle,
    Reachable,
};

DefineEnumStrings(Operation, {
    {Operation::SetTile, "Set"},
    {Operation::FloodFill, "Fill"},
    {Operation::Visible, "Visible"},
    {Operation::Cone, "Cone"},
    {Operation::PathFind, "Path"},
    {Operation::Circle, "Circle"},
    {Operation::Reachable, "Reach"},
});

int Main(const std::vector<std::string> &args) {
    using Gorgon::PI;
    Gorgon::Initialize("gridtest");
    UI::Window window({1135, 880}, "Grid Test");
    UI::Initialize(8);

    const int W = 32, H = 32;
    Point from = {16, 20};
    Point to = {25, 12};
    
    const std::string dataDir = FS::Join(
        Gorgon::OS::User::GetDataPath(), 
        "Gorgon",
        "Testing"
    );
    const std::string mapPath = FS::Join(dataDir, "ManualTestGrid.map.json");
    std::cout << "Map path: " << mapPath << std::endl;

    Grid<Tile, TileTraits> map(35, 25);
    if(FS::IsFile(mapPath)) {
        try {
            Gorgon::Containers::LoadJSON(map, mapPath);
        }
        catch(const std::exception &ex) {
            std::cerr << "Failed to load map from " << mapPath << ": " << ex.what() << std::endl;
        }
    }
    Grid<bool> highlighted(map.GetSize());

    struct UndoState {
        Grid<Tile::Type> grid;
        std::chrono::time_point<std::chrono::steady_clock> first, last;
    };

    std::vector<UndoState> undoStack;


    Widgets::Panel tools(Gorgon::Widgets::Registry::Panel_Top);
    tools.ResizeInterior({1, 2});
    tools.SetWidth(100_perc);

    window.Add(tools);

    tools.AddNextTo("Tile: ").Resize(2, 1);
    Widgets::DropdownList<Tile::Type> tiletype(begin(Gorgon::Enumerate<Tile::Type>()), end(Gorgon::Enumerate<Tile::Type>()));
    tools.AddNextTo(tiletype);
    tiletype = Tile::Grass;

    tools.AddNextTo(" ").Resize(1, 1);
    tools.AddNextTo("Radius: ").Resize(2, 1);
    Widgets::Integerbox radius;
    radius = 3;
    radius.SetWidth(1);
    tools.AddNextTo(radius);


    auto &l = tools.AddNextTo("Tools: ");
    l.Resize(2, 1);
    l.Move(0, 1);    
    UI::RadioControl<Operation> operation;
    for(auto e : Gorgon::Enumerate<Operation>()) {
        auto &chk = *new Widgets::Checkbox(Gorgon::Widgets::Registry::Checkbox_Button);
        chk.SetText(Gorgon::String::From(e));
        chk.SetWidth(2.5);
        tools.Own(chk);
        tools.AddNextTo(chk);
        operation.Add(e, chk);
    }
    operation = Operation::SetTile;

    Widgets::Label status;
    status.SetWidth(6);
    tools.AddNextTo(" ").Resize(1, 1);
    tools.AddNextTo(status);

    window.ClosingEvent.Register([&]() {
        window.Quit();
    });

    Widgets::Layerbox layerbox(Gorgon::Widgets::Registry::Layerbox_Regular);
    window.AddUnder(layerbox);

    layerbox.Resize(100_perc, UI::Pixels(window.GetHeight() - layerbox.GetCurrentLocation().Y));


    Graphics::Layer layer;
    layerbox.GetLayer().Add(layer);
    layer.Move(1, 1);

    Graphics::Bitmap highlight({W+1, H+1}, Graphics::ColorMode::RGBA);
    highlight.Clear();
    highlight.ForAllPixels([&](int x, int y) {
        if(x == 0 || y == 0 || x == W || y == H) highlight.SetRGBAAt(x, y, Color::Black);
        else if((x + y) % 2) highlight.SetRGBAAt(x, y, {Color::Black, 128});
        else highlight.SetRGBAAt(x, y, {Color::White, 128});
    });
    highlight.Prepare();

    auto render = [&]() {
        layer.Clear();

        map.ForEach([&](int x, int y, const Tile &tile) {
            Graphics::RGBA color;
            
            switch(tile.type) {
                default: color = {Color::Black, Color::Blue, 0.2}; break;
                case Tile::Grass: color = Color::GrassGreen; break;
                case Tile::Dirt: color = Color::LightBrown; break;
                case Tile::Wall: color = Color::DarkGrey; break;
                case Tile::Water: color = Color::SeaBlue; break;
            }
            
            layer.Draw(x * W, y * H, W - 1, H - 1, color);
        });

        highlighted.ForEachTrue([&](int x, int y){
            highlight.Draw(layer, x * W-1, y * H-1);
        });
    };

    operation.ChangedEvent.Register([&](Operation e) {
        if(e == Operation::PathFind) {
            highlighted.Clear();
            map.FindPath(from, to).On(highlighted).Fill(true);
            render();
        }
        else {
            highlighted.Clear();
            render();
        }
    });

    Input::Layer mouse;
    layerbox.GetLayer().Add(mouse);
    mouse.Move(1, 1);

    auto push_undo = [&]() {
        bool createNew = true;
        if(!undoStack.empty()) {
            auto &last = undoStack.back();
            auto now = std::chrono::steady_clock::now();
            if(
                std::chrono::duration_cast<std::chrono::milliseconds>(now - last.last).count() < 750 &&
                std::chrono::duration_cast<std::chrono::milliseconds>(now - last.first).count() < 5000
            ) {
                createNew = false;
                last.last = now;
            }
        }
        if(createNew) {
            undoStack.push_back({map.ToGrid<Tile::Type>(), std::chrono::steady_clock::now(), std::chrono::steady_clock::now()});

            if(undoStack.size() > 10) {
                undoStack.erase(begin(undoStack), begin(undoStack) + (undoStack.size() - 10));
            }
        }
    };

    auto undo = [&]() {
        if(undoStack.empty()) return;

        auto &last = undoStack.back();
        map.CopyFrom(last.grid, 0, 0);
        undoStack.pop_back();
        render();
    };

    tools.AddNextTo(" ", radius).Resize(1, 1);

    Widgets::Button undobtn;
    undobtn.SetText("Undo");
    undobtn.SetWidth(2);
    undobtn.ClickEvent.Register(undo);
    tools.AddNextTo(undobtn);

    Widgets::Button clear;
    clear.SetText("Clear");
    clear.SetWidth(2);
    clear.ClickEvent.Register([&]() {
        push_undo();
        map.Clear();
        render();
    });
    tools.AddNextTo(clear);

    tools.AddNextTo(" ").Resize(1, 1);

    Widgets::Button save;
    save.SetText("Save");
    save.SetWidth(2);
    save.ClickEvent.Register([&]() {
        Gorgon::Resource::File file;
        
        auto &res = file.Root().CreateNew<Gorgon::Resource::Grid>();
        res.FromGrid(map, [] (const Tile &tile) {
            return tile.type;
        });

        file.Save(FS::Join(dataDir, "test.gor"));
    });
    tools.AddNextTo(save);

    Widgets::Button load;
    load.SetText("Load");
    load.SetWidth(2);
    load.ClickEvent.Register([&]() {
        Gorgon::Resource::File file;

        try {
            file.LoadFile(FS::Join(dataDir, "test.gor"));
        }
        catch(const std::exception &ex) {
            UI::ShowMessage("Load error", ex.what());
            return;
        }

        map.Assign(file.Root().Get<Gorgon::Resource::Grid>(0).ToGrid<Tile::Type>());
        highlighted.Resize(map.GetSize());

        render();
    });
    tools.AddNextTo(load);

    Widgets::Button quit;
    quit.SetText("Quit");
    quit.SetWidth(2);
    quit.ClickEvent.Register([&]() {
        window.Quit();
    });
    tools.AddNextTo(" ").Resize(1, 1);
    tools.AddNextTo(quit);

    bool button_down = false;
    Point last_mouse_pos = {-1, -1};
    mouse.SetDown([&](Point p, auto btn) {
        if(btn == Input::Mouse::Button::Left && operation == Operation::SetTile) {
            button_down = true;
            last_mouse_pos = {-1, -1};
            return true;
        }

        return false;
    });
    mouse.SetUp([&](Point p, auto btn) {
        p = p / Gorgon::Geometry::Size(W, H);

        if(btn == Input::Mouse::Button::Left && operation == Operation::SetTile) {
            button_down = false;
            return true;
        }
        else if(operation == Operation::FloodFill) {
            if(!tiletype.List.HasSelectedItem()) return true;

            push_undo();

            map.FloodFill(p, tiletype.Get());
        }
        else if(operation == Operation::Cone) {
            if(btn == Input::Mouse::Button::Right) {
                to = p;
            }

            highlighted.Clear();
            map.VisibleCells(p, to.Angle(p), PI/3, radius.Get()).On(highlighted).Fill(true);
        }
        else if(operation == Operation::PathFind) {
            if(btn == Input::Mouse::Button::Left) {
                from = p;
            }
            else if(btn == Input::Mouse::Button::Right) {
                to = p;
            }

            highlighted.Clear();
            map.FindPath(from, to).On(highlighted).Fill(true);
        }
        else if(operation == Operation::Circle || operation == Operation::Reachable || operation == Operation::Visible) {
            push_undo();
            highlighted.Filter(true).On(map).Shuffle();
        }

        render();
        return false;
    });
    mouse.SetMove([&](Point p) {
        p = p / Gorgon::Geometry::Size(W, H);

        if(p == last_mouse_pos) return true;
        last_mouse_pos = p;

        status.SetText(Gorgon::String::Concat("X: ", p.X, " Y: ", p.Y));

        if(!map.IsInside(p)) return true;

        if(button_down && operation == Operation::SetTile) {
            if(!tiletype.List.HasSelectedItem()) return true;
            if(map(p).type == tiletype.Get()) return true;

            push_undo();
            map(p.X, p.Y).type = tiletype;
            render();
        }
        else if(operation == Operation::Visible) {
            highlighted.Clear();
            
            map.VisibleCells(p, radius.Get()).On(highlighted).Fill(true);
            render();
        }
        else if(operation == Operation::Cone) {
            highlighted.Clear();
            map.VisibleCells(p, to.Angle(p), PI/3, radius.Get()).On(highlighted).Fill(true);
            render();
        }
        else if(operation == Operation::Circle) {
            highlighted.Clear();
            
            // Highlight non-empty cells within a circle of the given radius around the mouse position
            map.Circle(p, radius.Get()).RemoveEmpty().On(highlighted).Fill(true);
            render();
        }
        else if(operation == Operation::Reachable) {
            highlighted.Clear();
            
            // Highlight non-empty cells within a circle of the given radius around the mouse position
            map.ReachableCells(p, radius.Get()).On(highlighted).Fill(true);
            render();
        }
        

        return true;
    });

    mouse.SetOver([&]() {
        //nothing, just to catch out event.
    });

    mouse.SetOut([&]() {
        if(operation == Operation::Visible || operation == Operation::Cone || operation == Operation::Circle || operation == Operation::Reachable) {
            highlighted.Clear();
            render();
        }
    });    


    render();

    window.Run();

    try {
        Gorgon::Filesystem::CreateDirectory(dataDir);
        Gorgon::Containers::SaveJSON(map, mapPath, 2);
    }
    catch(const std::exception &ex) {
        std::cerr << "Failed to save map to " << mapPath << ": " << ex.what() << std::endl;
    }

    return 0;
}