#include "GraphicsHelper.h"

#include <Gorgon/Animation.h>
#include <Gorgon/Audio.h>
#include <Gorgon/Audio/Controllers.h>
#include <Gorgon/Audio/PositionalControllers.h>
#include <Gorgon/Audio/Environment.h>
#include <Gorgon/Containers/Wave.h>
#include <Gorgon/Multimedia/Wave.h>
#include <Gorgon/Encoding/JSON.h>
#include <Gorgon/Struct.h>
#include <Gorgon/Input/Layer.h>
#include <Gorgon/CGI.h>
#include <Gorgon/CGI/Circle.h>
#include <Gorgon/CGI/Line.h>
#include <Gorgon/Geometry/PointList.h>
#include <Gorgon/Time.h>
#include <Gorgon/Widgets/Button.h>
#include <Gorgon/Widgets/Checkbox.h>
#include <Gorgon/Widgets/ColorPicker.h>
#include <Gorgon/Widgets/Dropdown.h>
#include <Gorgon/Widgets/Label.h>
#include <Gorgon/Widgets/Layerbox.h>
#include <Gorgon/Widgets/Listbox.h>
#include <Gorgon/Widgets/Numberbox.h>
#include <Gorgon/Widgets/Textbox.h>
#include <Gorgon/UI/Window.h>

#include <algorithm>
#include <cmath>
#include <deque>
#include <filesystem>
#include <fstream>
#include <functional>
#include <memory>
#include <sstream>

/*
 * Positional audio test application.
 *
 * Scenarios are stored as JSON in Testing/Source/Manual/AudioScenarios/. The JSON system does
 * not support polymorphism, therefore entities and actions are flat structs that carry a "kind"
 * and a "type" tag (stored as integers) and only the fields relevant to that tag are used.
 *
 * Audio of every entity is rendered up front into a mono wave (up to the time limit), then the
 * controllers play the rendered waves while the simulation clock issues the movement commands.
 *
 * The "expected" (hollow) rings on the map are an independent kinematics simulation that mirrors
 * the documented controller behavior. The solid shapes are read back from the audio controllers
 * and the listener, so any difference between the two is a bug in the audio system. 
 */

using namespace Gorgon;
using namespace Gorgon::UI::literals;
using Gorgon::UI::Pixels;
namespace fs = std::filesystem;
using Encoding::JSON;

// ----------------------------------------------------------------------------------------------
// Data model
// ----------------------------------------------------------------------------------------------

enum EntityKind {
    KindListener,
    KindBasic,
    KindPositional,
    KindAdvanced
};

DefineEnumStrings(EntityKind, {
    {KindListener,   "Listener"},
    {KindBasic,      "Basic"},
    {KindPositional, "Positional"},
    {KindAdvanced,   "Advanced"}
});

enum ActionType {
    ActPlaySine,
    ActChangeFrequency,
    ActStopPlaying,
    ActStartMoving,
    ActStopMoving,
    ActJumpTo,
    ActRotateTo,
    ActStopRotating,
    ActSnapRotation
};

DefineEnumStrings(ActionType, {
    {ActPlaySine,        "Play sine"},
    {ActChangeFrequency, "Change frequency"},
    {ActStopPlaying,     "Stop playing"},
    {ActStartMoving,     "Start moving"},
    {ActStopMoving,      "Stop moving"},
    {ActJumpTo,          "Jump to"},
    {ActRotateTo,        "Rotate to (listener)"},
    {ActStopRotating,    "Stop rotating (listener)"},
    {ActSnapRotation,    "Snap rotation (listener)"}
});

/// Global settings of a scenario
struct SettingsData {
    float unitspermeter     = 1.f;
    float speedofsound      = 340.29f;
    float attenuation       = 0.1f;
    float maxdistance       = 200.f;
    float headradius        = 0.15f;
    float nonblocked        = 0.2f;
    float auricleangle      = 0.f;
    float recordingdistance = 1.f;
    float microstep         = 0.002f; //seconds
    float simspeed          = 1.f;
    float timelimit         = 30.f;   //seconds
    float mapzoom           = 20.f;   //pixels per unit
    bool  showvectors       = true;

    DefineStructMembers(SettingsData, unitspermeter, speedofsound, attenuation, maxdistance, headradius, 
        nonblocked, auricleangle, recordingdistance, microstep, simspeed, timelimit, mapzoom, showvectors)
};

/// A single timed action. Only the fields relevant to the type are used. Angles are in degrees.
struct ActionData {
    float time      = 0.f;  //seconds, start time
    int   type      = ActPlaySine;
    float frequency = 440.f;
    float volume    = 0.5f;
    float duration  = 0.f;  //frequency slide duration in seconds
    float x         = 0.f;
    float y         = 0.f;
    float z         = 0.f;
    float speed     = 1.f;
    float accel     = 0.f;
    float angle     = 0.f;
    float rotspeed  = 90.f;
    float rotaccel  = 0.f;

    DefineStructMembers(ActionData, time, type, frequency, volume, duration, x, y, z, speed, accel, angle, 
        rotspeed, rotaccel)
};

/// Persistent part of an entity. The action list is stored next to this in JSON.
struct EntityData {
    std::string name;
    int   kind = KindAdvanced;
    float r = 1.f, g = 1.f, b = 1.f;
    float x = 0.f, y = 0.f, z = 0.f;
    float rotation = 0.f; //degrees, listener only

    DefineStructMembers(EntityData, name, kind, r, g, b, x, y, z, rotation)
};

/// Returns whether the given action type makes sense for the given entity kind
bool IsAllowed(int kind, int type) {
    switch(type) {
    case ActPlaySine:
    case ActChangeFrequency:
    case ActStopPlaying:
        return kind != KindListener;
    case ActStartMoving:
    case ActStopMoving:
        return kind == KindListener || kind == KindAdvanced;
    case ActJumpTo:
        return kind != KindBasic;
    case ActRotateTo:
    case ActStopRotating:
    case ActSnapRotation:
        return kind == KindListener;
    }
    
    return false;
}

float NormalizeAngle(float angle) {
    angle = std::fmod(angle + PI, 2.f * PI);
    if(angle < 0)
        angle += 2.f * PI;
    return angle - PI;
}

float ToRad(float deg) { return deg * PI / 180.f; }

/// Expected kinematics, mirrors the behavior of listener and advanced controller
struct Shadow {
    Geometry::Point3D loc, vel, tvel, target;
    bool  hastarget = false;
    float accel     = 0;
    
    float rot = 0, rvel = 0, trvel = 0, rtarget = 0, racc = 0;
    bool  hasrtarget = false;
    
    void Reset(Geometry::Point3D l, float r) {
        *this = Shadow();
        loc = l;
        rot = NormalizeAngle(r);
    }
    
    void Jump(Geometry::Point3D l) {
        loc = l; vel = {}; tvel = {}; hastarget = false;
    }
    
    void SetVelocity(Geometry::Point3D v) {
        vel = v; tvel = v; hastarget = false;
    }
    
    void StartMoving(Geometry::Point3D t, float speed, float acc) {
        accel = acc;
        auto d = t - loc;
        auto dist = d.Distance();
        tvel = dist > 0 ? d * (speed / dist) : Geometry::Point3D{};
        target = t;
        hastarget = true;
    }
    
    void Snap(float r) {
        rot = NormalizeAngle(r); rvel = 0; trvel = 0; hasrtarget = false;
    }
    
    void RotateTo(float t, float maxspeed, float acc) {
        racc = acc;
        auto diff = NormalizeAngle(t - rot);
        trvel = diff > 0 ? std::abs(maxspeed) : (diff < 0 ? -std::abs(maxspeed) : 0.f);
        rtarget = NormalizeAngle(t);
        hasrtarget = true;
    }
    
    void StopRotating() {
        rvel = 0; trvel = 0; hasrtarget = false;
    }
    
    void Step(float seconds) {
        auto vd = tvel - vel;
        auto dl = vd.Distance();
        auto mc = accel * seconds;
        if(accel <= 0 || dl <= mc)
            vel = tvel;
        else
            vel += vd * (mc / dl);
        
        auto remaining = target - loc;
        auto step = vel * seconds;
        if(hastarget && step.Distance() > 0 && remaining * step >= step * step) {
            loc = target; vel = {}; tvel = {}; hastarget = false;
        }
        else
            loc = loc + step;
        
        auto rd = trvel - rvel;
        auto rmc = racc * seconds;
        if(racc <= 0 || std::abs(rd) <= rmc)
            rvel = trvel;
        else
            rvel += rd > 0 ? rmc : -rmc;
        
        auto rrem = NormalizeAngle(rtarget - rot);
        auto rstep = rvel * seconds;
        if(hasrtarget && std::abs(rstep) > 0 && ((rrem >= 0 && rstep >= rrem) || (rrem <= 0 && rstep <= rrem))) {
            rot = rtarget; rvel = 0; trvel = 0; hasrtarget = false;
        }
        else if(rstep != 0)
            rot = NormalizeAngle(rot + rstep);
    }
};

/// Editor entity along with its runtime state
struct Entity {
    EntityData data;
    std::vector<ActionData> actions;
    
    //runtime
    std::unique_ptr<Multimedia::Wave>     wave;
    std::unique_ptr<Audio::BasicController> controller;
    std::vector<ActionData> sorted;
    size_t next = 0;
    Shadow shadow;
};

struct Scenario {
    std::string name;
    SettingsData settings;
    std::vector<Entity> entities;
};

// ----------------------------------------------------------------------------------------------
// Persistence
// ----------------------------------------------------------------------------------------------

fs::path ScenarioDirectory() {
    return fs::path(__FILE__).parent_path() / "AudioScenarios";
}

void SaveScenario(const Scenario &sc) {
    fs::create_directories(ScenarioDirectory());
    
    JSON::Array entities;
    for(auto &e : sc.entities) {
        auto ev = JSON::Value::FromStruct(e.data);
        
        JSON::Array actions;
        for(auto &a : e.actions)
            actions.push_back(JSON::Value::FromStruct(a));
        
        ev.Set("actions", JSON::Value(std::move(actions)));
        entities.push_back(std::move(ev));
    }
    
    JSON::Object root;
    root["settings"] = JSON::Value::FromStruct(sc.settings);
    root["entities"] = JSON::Value(std::move(entities));
    
    std::ofstream out(ScenarioDirectory() / (sc.name + ".json"));
    out << Encoding::Json.Encode(JSON::Value(std::move(root)), 2);
}

bool LoadScenario(const fs::path &path, Scenario &sc) {
    try {
        auto root = Encoding::Json.ParseFile(path.string());
        
        Scenario result;
        result.name     = path.stem().string();
        result.settings = root["settings"].ToStruct<SettingsData>();
        
        for(auto &ev : std::get<JSON::Array>(root["entities"].GetVariant())) {
            Entity e;
            e.data = ev.ToStruct<EntityData>();
            
            if(ev.Has("actions")) {
                for(auto &av : std::get<JSON::Array>(ev["actions"].GetVariant()))
                    e.actions.push_back(av.ToStruct<ActionData>());
            }
            
            result.entities.push_back(std::move(e));
        }
        
        //listener is mandatory and always first
        auto it = std::find_if(result.entities.begin(), result.entities.end(), [](Entity &e) { return e.data.kind == KindListener; });
        if(it == result.entities.end()) {
            Entity l;
            l.data.name = "Listener";
            l.data.kind = KindListener;
            result.entities.insert(result.entities.begin(), std::move(l));
        }
        else if(it != result.entities.begin()) {
            std::rotate(result.entities.begin(), it, it + 1);
        }
        
        sc = std::move(result);
        
        return true;
    }
    catch(const std::exception &ex) {
        std::cerr << "Cannot load " << path << ": " << ex.what() << std::endl;
        
        return false;
    }
}

Scenario NewScenario(const std::string &name) {
    Scenario sc;
    sc.name = name;
    
    Entity l;
    l.data.name = "Listener";
    l.data.kind = KindListener;
    sc.entities.push_back(std::move(l));
    
    return sc;
}

// ----------------------------------------------------------------------------------------------
// Audio rendering
// ----------------------------------------------------------------------------------------------

/// Renders the audio actions of an entity into a mono wave. Phase is continuous across frequency
/// changes. Returns false if the entity has no audio actions.
bool RenderAudio(Entity &e, float timelimit, unsigned rate, Multimedia::Wave &target) {
    std::vector<ActionData> events;
    for(auto &a : e.sorted) {
        if(a.type == ActPlaySine || a.type == ActChangeFrequency || a.type == ActStopPlaying)
            events.push_back(a);
    }
    
    if(events.empty())
        return false;
    
    unsigned long size = (unsigned long)(timelimit * rate);
    Containers::Wave wave(size, rate, {Audio::Channel::Mono});
    
    double phase = 0, freq = 0, slidefrom = 0, slideto = 0, slidestart = 0, slidelength = 0;
    float  volume = 0;
    bool   on = false, sliding = false;
    size_t ev = 0;
    unsigned long ind = 0;
    
    for(auto elm : wave) {
        double t = double(ind) / rate;
        
        while(ev < events.size() && events[ev].time <= t) {
            auto &a = events[ev++];
            
            switch(a.type) {
            case ActPlaySine:
                on = true; freq = a.frequency; volume = a.volume; sliding = false;
                break;
            case ActChangeFrequency:
                if(a.duration <= 0) {
                    freq = a.frequency; sliding = false;
                }
                else {
                    sliding = true; slidefrom = freq; slideto = a.frequency; 
                    slidestart = a.time; slidelength = a.duration;
                }
                break;
            case ActStopPlaying:
                on = false; sliding = false;
                break;
            }
        }
        
        if(sliding) {
            double s = (t - slidestart) / slidelength;
            if(s >= 1) {
                s = 1; sliding = false;
            }
            
            freq = slidefrom + (slideto - slidefrom) * s;
        }
        
        elm[0] = on ? volume * (float)std::sin(phase) : 0.f;
        phase += 2 * PI * freq / rate;
        phase = std::fmod(phase, 2 * PI);
        
        ind++;
    }
    
    target.Assume(std::move(wave));
    
    return true;
}

// ----------------------------------------------------------------------------------------------
// Application
// ----------------------------------------------------------------------------------------------

enum class SimState {
    Stopped,
    Running,
    Paused
};

int main() {
    basic_Application<UI::Window> app("positionalaudio", "Positional Audio Test", "", 0, 0x80, {1500, 900});
    
    Audio::Log.InitializeConsole();
    
    Scenario sc = NewScenario("untitled");
    
    SimState state   = SimState::Stopped;
    float    simtime = 0;
    bool     updating = false;
    int      selscn = -1, selent = 0, selact = -1;
    
    std::vector<std::string> scenarionames;
    Animation::Governor simgov;
    
    auto &env = Audio::Environment::Current;
    auto &listener = env.GetListener();
    
    auto currententity = [&]() -> Entity * {
        if(selent < 0 || selent >= (int)sc.entities.size())
            return nullptr;
        
        return &sc.entities[selent];
    };
    
    auto currentaction = [&]() -> ActionData * {
        auto e = currententity();
        if(!e || selact < 0 || selact >= (int)e->actions.size())
            return nullptr;
        
        return &e->actions[selact];
    };
    
    // -------------------------------------------------------------------------- widgets: lists
    
    const int leftx = 5, leftw = 240;
    
    Widgets::Label scenariolabel("Scenarios");
    Widgets::SimpleListbox<std::string> scenariolist;
    Widgets::Button newscenario("New"), savescenario("Save"), deletescenario("Delete");
    
    Widgets::Label entitylabel("Entities");
    Widgets::SimpleListbox<std::string> entitylist;
    Widgets::Button addbasic("+Basic"), addpositional("+Pos."), addadvanced("+Adv."), deleteentity("Delete");
    
    Widgets::Label actionlabel("Actions");
    Widgets::SimpleListbox<std::string> actionlist;
    Widgets::Button addaction("Add"), deleteaction("Delete");
    
    auto place = [&](UI::Widget &w, int x, int y, int width, int height) {
        app.wind.Add(w);
        w.Move(Pixels(x, y));
        w.Resize(Pixels(width, height));
    };
    
    place(scenariolabel,  leftx,       5,   leftw,    24);
    place(scenariolist,   leftx,       30,  leftw,    150);
    place(newscenario,    leftx,       184, 76,       28);
    place(savescenario,   leftx + 80,  184, 76,       28);
    place(deletescenario, leftx + 160, 184, 76,       28);
    
    place(entitylabel,    leftx,       220, leftw,    24);
    place(entitylist,     leftx,       245, leftw,    200);
    place(addbasic,       leftx,       449, 58,       28);
    place(addpositional,  leftx + 60,  449, 58,       28);
    place(addadvanced,    leftx + 120, 449, 58,       28);
    place(deleteentity,   leftx + 180, 449, 58,       28);
    
    place(actionlabel,    leftx,       485, leftw,    24);
    place(actionlist,     leftx,       510, leftw,    330);
    place(addaction,      leftx,       844, 116,      28);
    place(deleteaction,   leftx + 120, 844, 116,      28);
    
    // -------------------------------------------------------------------------- widgets: map
    
    const int mapx = 250, mapw = 560, maph = 560;
    
    Widgets::Layerbox maplayerbox{Widgets::Registry::Layerbox_Regular};
    Graphics::Layer   mapgfx;
    Input::Layer      mapinput;
    place(maplayerbox, mapx, 5, mapw, maph);
    maplayerbox.GetLayer().Add(mapgfx);
    maplayerbox.GetLayer().Add(mapinput);
    
    Graphics::Bitmap mapbmp(mapw - 8, maph - 8, Graphics::ColorMode::RGBA);
    
    // -------------------------------------------------------------------------- widgets: fields
    
    struct Field {
        Field(const std::string &text) : label(text) { }
        
        Widgets::Label label;
        Widgets::Numberbox box;
        std::function<float()> get;
        std::function<void(float)> set;
    };
    
    std::deque<Field> fields;
    
    std::function<void()> refreshlists;
    
    auto addfield = [&](const std::string &name, int x, int y, std::function<float()> get, std::function<void(float)> set) {
        auto &f = fields.emplace_back(name);
        f.get = get;
        f.set = set;
        
        place(f.label, x,      y, 100, 26);
        place(f.box,   x + 100, y, 90,  26);
        
        f.box.ChangedEvent.Register([&f, &updating, &refreshlists] {
            if(updating)
                return;
            
            f.set((float)f.box);
            
            refreshlists();
        });
        
        return &f;
    };
    
    const int rightx = 820, rightw = 190;
    
    // entity properties
    Widgets::Label entityprops("Selected entity");
    place(entityprops, rightx, 5, 380, 24);
    
    Widgets::Textbox entityname;
    place(entityname, rightx, 30, 380, 26);
    
    Widgets::ColorPicker entitycolor;
    place(entitycolor, rightx, 60, 380, 26);
    
    auto ent = [&]() -> EntityData & {
        static EntityData dummy;
        auto e = currententity();
        return e ? e->data : dummy;
    };
    
    addfield("X",   rightx,       90, [&] { return ent().x; },   [&](float v) { ent().x = v; });
    addfield("Y",   rightx + 190, 90, [&] { return ent().y; },   [&](float v) { ent().y = v; });
    addfield("Z",   rightx,       120, [&] { return ent().z; },  [&](float v) { ent().z = v; });
    addfield("Rotation \xC2\xB0", rightx + 190, 120, [&] { return ent().rotation; }, [&](float v) { ent().rotation = v; });
    
    // action properties
    Widgets::Label actionprops("Selected action (angles in degrees)");
    place(actionprops, rightx, 160, 380, 24);
    
    auto act = [&]() -> ActionData & {
        static ActionData dummy;
        auto a = currentaction();
        return a ? *a : dummy;
    };
    
    Widgets::DropdownList<ActionType> actiontype(begin(Enumerate<ActionType>()), end(Enumerate<ActionType>()));
    place(actiontype, rightx, 190, 380, 26);
    
    addfield("Start time (s)", rightx,       220, [&] { return act().time; },      [&](float v) { act().time = v; });
    addfield("Frequency",      rightx + 190, 220, [&] { return act().frequency; }, [&](float v) { act().frequency = v; });
    addfield("Volume",         rightx,       250, [&] { return act().volume; },    [&](float v) { act().volume = v; });
    addfield("Slide (s)",      rightx + 190, 250, [&] { return act().duration; },  [&](float v) { act().duration = v; });
    addfield("Target X",       rightx,       280, [&] { return act().x; },         [&](float v) { act().x = v; });
    addfield("Target Y",       rightx + 190, 280, [&] { return act().y; },         [&](float v) { act().y = v; });
    addfield("Target Z",       rightx,       310, [&] { return act().z; },         [&](float v) { act().z = v; });
    addfield("Speed",          rightx + 190, 310, [&] { return act().speed; },     [&](float v) { act().speed = v; });
    addfield("Acceleration",   rightx,       340, [&] { return act().accel; },     [&](float v) { act().accel = v; });
    addfield("Angle",          rightx + 190, 340, [&] { return act().angle; },     [&](float v) { act().angle = v; });
    addfield("Rot. speed",     rightx,       370, [&] { return act().rotspeed; },  [&](float v) { act().rotspeed = v; });
    addfield("Rot. accel.",    rightx + 190, 370, [&] { return act().rotaccel; },  [&](float v) { act().rotaccel = v; });
    
    // global settings
    Widgets::Label settingsprops("Global settings");
    place(settingsprops, rightx, 410, 380, 24);
    
    auto &s = sc.settings; //reference stays valid, scenario is assigned member-wise, never replaced
    (void)s;
    
    auto set = [&]() -> SettingsData & { return sc.settings; };
    
    addfield("Units / meter",   rightx,       440, [&] { return set().unitspermeter; },     [&](float v) { set().unitspermeter = v; });
    addfield("Speed of sound",  rightx + 190, 440, [&] { return set().speedofsound; },      [&](float v) { set().speedofsound = v; });
    addfield("Attenuation",     rightx,       470, [&] { return set().attenuation; },       [&](float v) { set().attenuation = v; });
    addfield("Max distance",    rightx + 190, 470, [&] { return set().maxdistance; },       [&](float v) { set().maxdistance = v; });
    addfield("Head radius",     rightx,       500, [&] { return set().headradius; },        [&](float v) { set().headradius = v; });
    addfield("Non blocked",     rightx + 190, 500, [&] { return set().nonblocked; },        [&](float v) { set().nonblocked = v; });
    addfield("Auricle angle",   rightx,       530, [&] { return set().auricleangle; },      [&](float v) { set().auricleangle = v; });
    addfield("Rec. distance",   rightx + 190, 530, [&] { return set().recordingdistance; }, [&](float v) { set().recordingdistance = v; });
    addfield("Microstep (s)",   rightx,       560, [&] { return set().microstep; },         [&](float v) { set().microstep = v; });
    addfield("Sim. speed",      rightx + 190, 560, [&] { return set().simspeed; },          [&](float v) { 
        set().simspeed = v; 
        
        if(state == SimState::Running) {
            simgov.SetTimeMultiplier(v);
        }
    });
    addfield("Time limit (s)",  rightx,       590, [&] { return set().timelimit; },         [&](float v) { set().timelimit = v; });
    addfield("Map zoom (px)",   rightx + 190, 590, [&] { return set().mapzoom; },           [&](float v) { set().mapzoom = std::max(v, 1.f); });
    
    Widgets::Checkbox showvectors("Show movement vectors");
    place(showvectors, rightx, 625, 380, 26);
    
    // simulation controls
    Widgets::Button startbtn("Start"), pausebtn("Pause"), resetbtn("Reset");
    place(startbtn, rightx,       665, 120, 32);
    place(pausebtn, rightx + 130, 665, 120, 32);
    place(resetbtn, rightx + 260, 665, 120, 32);
    
    Widgets::Label timelabel("t = 0.00 s");
    place(timelabel, rightx, 705, 380, 26);
    
    Widgets::Label notelabel("Solid = read back from audio system. Hollow ring = expected motion.");
    place(notelabel, rightx, 735, 380, 50);
    
    // -------------------------------------------------------------------------- list refresh
    
    auto entitytext = [](const Entity &e) {
        return std::string("[") + String::From((EntityKind)e.data.kind) + "] " + e.data.name;
    };
    
    auto actiontext = [](const ActionData &a) {
        std::stringstream ss;
        ss.precision(2);
        ss << std::fixed << a.time << "s  " << String::From((ActionType)a.type);
        return ss.str();
    };
    
    auto refreshscenarios = [&] {
        updating = true;
        
        scenarionames.clear();
        scenariolist.Clear();
        
        std::error_code ec;
        if(fs::exists(ScenarioDirectory(), ec)) {
            for(auto &p : fs::directory_iterator(ScenarioDirectory())) {
                if(p.path().extension() == ".json")
                    scenarionames.push_back(p.path().stem().string());
            }
        }
        
        std::sort(scenarionames.begin(), scenarionames.end());
        
        selscn = -1;
        for(int i = 0; i < (int)scenarionames.size(); i++) {
            scenariolist.Add(scenarionames[i]);
            
            if(scenarionames[i] == sc.name)
                selscn = i;
        }
        
        if(selscn >= 0)
            scenariolist.SetSelectedIndex(selscn);
        
        updating = false;
    };
    
    auto refreshentities = [&] {
        updating = true;
        
        entitylist.Clear();
        for(auto &e : sc.entities)
            entitylist.Add(entitytext(e));
        
        if(selent >= (int)sc.entities.size())
            selent = (int)sc.entities.size() - 1;
        
        if(selent >= 0)
            entitylist.SetSelectedIndex(selent);
        
        updating = false;
    };
    
    auto refreshactions = [&] {
        updating = true;
        
        actionlist.Clear();
        
        auto e = currententity();
        if(e) {
            for(auto &a : e->actions)
                actionlist.Add(actiontext(a));
            
            if(selact >= (int)e->actions.size())
                selact = (int)e->actions.size() - 1;
            
            if(selact >= 0)
                actionlist.SetSelectedIndex(selact);
        }
        else {
            selact = -1;
        }
        
        updating = false;
    };
    
    auto refreshfields = [&] {
        updating = true;
        
        for(auto &f : fields)
            f.box = f.get();
        
        auto e = currententity();
        if(e) {
            entityname = e->data.name;
            entitycolor = Graphics::RGBAf(e->data.r, e->data.g, e->data.b, 1.f);
        }
        
        auto a = currentaction();
        if(a)
            actiontype = (ActionType)a->type;
        
        showvectors = sc.settings.showvectors;
        
        updating = false;
    };
    
    //refreshes only the texts, used while typing in fields
    refreshlists = [&] {
        updating = true;
        
        for(int i = 0; i < (int)sc.entities.size() && i < entitylist.GetCount(); i++)
            entitylist[i] = entitytext(sc.entities[i]);
        
        auto e = currententity();
        if(e) {
            for(int i = 0; i < (int)e->actions.size() && i < actionlist.GetCount(); i++)
                actionlist[i] = actiontext(e->actions[i]);
        }
        
        updating = false;
    };
    
    auto refreshall = [&] {
        refreshscenarios();
        refreshentities();
        refreshactions();
        refreshfields();
    };
    
    // -------------------------------------------------------------------------- simulation
    
    auto initialloc = [](const Entity &e) {
        return Geometry::Point3D(e.data.x, e.data.y, e.data.z);
    };
    
    auto sortactions = [](std::vector<ActionData> &v) {
        std::stable_sort(v.begin(), v.end(), [](const ActionData &l, const ActionData &r) { return l.time < r.time; });
    };
    
    auto stopsimulation = [&] {
        Animation::Governor::Default().Activate();
        
        for(auto &e : sc.entities) {
            e.controller.reset();
            e.wave.reset();
            e.next = 0;
            e.shadow.Reset(initialloc(e), ToRad(e.data.rotation));
        }
        
        if(!sc.entities.empty()) {
            auto &l = sc.entities[0];
            
            listener.Move(initialloc(l));
            listener.Rotate(ToRad(l.data.rotation));
        }
        
        simtime = 0;
        state   = SimState::Stopped;
        
        startbtn.Text = "Start";
    };
    
    auto startsimulation = [&] {
        auto &st = sc.settings;
        
        env.SetUnitsPerMeter(st.unitspermeter);
        env.SetSpeedOfSound(st.speedofsound);
        env.SetAttuniationFactor(st.attenuation);
        env.SetMaxDistance(st.maxdistance);
        env.SetHeadRadius(st.headradius);
        env.SetNonBlocked(st.nonblocked);
        env.SetAuricleAngle(st.auricleangle);
        env.SetRecordingDistance(st.recordingdistance);
        env.SetMicrostepDuration(st.microstep);
        
        unsigned rate = Audio::Current.IsValid() && Audio::Current.GetSampleRate() > 0 ? Audio::Current.GetSampleRate() : 44100;
        
        for(auto &e : sc.entities) {
            e.sorted = e.actions;
            sortactions(e.sorted);
            e.next = 0;
            e.shadow.Reset(initialloc(e), ToRad(e.data.rotation));
            
            if(e.data.kind == KindListener)
                continue;
            
            e.wave = std::make_unique<Multimedia::Wave>();
            bool hasaudio = RenderAudio(e, st.timelimit, rate, *e.wave);
            
            switch(e.data.kind) {
            case KindBasic:
                e.controller = std::make_unique<Audio::BasicController>();
                break;
            case KindPositional:
                e.controller = std::make_unique<Audio::PositionalController>();
                static_cast<Audio::PositionalController&>(*e.controller).Move(initialloc(e));
                break;
            case KindAdvanced:
                e.controller = std::make_unique<Audio::AdvancedPositionalController>();
                static_cast<Audio::AdvancedPositionalController&>(*e.controller).Move(initialloc(e));
                break;
            }
            
            if(hasaudio)
                e.controller->SetData(*e.wave);
        }
        
        auto &l = sc.entities[0];
        listener.Move(initialloc(l));
        listener.Rotate(ToRad(l.data.rotation));
        
        simtime = 0;
        
        for(auto &e : sc.entities) {
            if(e.controller && e.controller->HasData())
                e.controller->Play();
        }
        
        simgov.SetTimeMultiplier(st.simspeed);
        simgov.Activate();
        
        state = SimState::Running;
        startbtn.Text = "Restart";
    };
    
    auto execute = [&](Entity &e, const ActionData &a) {
        Geometry::Point3D target(a.x, a.y, a.z);
        
        switch(e.data.kind) {
        case KindListener:
            switch(a.type) {
            case ActStartMoving:
                listener.Move(target, a.speed, a.accel);
                e.shadow.StartMoving(target, a.speed, a.accel);
                break;
            case ActStopMoving:
                listener.SetVelocity(Geometry::Point3D{});
                e.shadow.SetVelocity({});
                break;
            case ActJumpTo:
                listener.Move(target);
                e.shadow.Jump(target);
                break;
            case ActRotateTo:
                listener.Rotate(ToRad(a.angle), ToRad(a.rotspeed), ToRad(a.rotaccel));
                e.shadow.RotateTo(ToRad(a.angle), ToRad(a.rotspeed), ToRad(a.rotaccel));
                break;
            case ActStopRotating:
                listener.SetRotationalSpeed(0);
                e.shadow.StopRotating();
                break;
            case ActSnapRotation:
                listener.Rotate(ToRad(a.angle));
                e.shadow.Snap(ToRad(a.angle));
                break;
            }
            break;
            
        case KindPositional:
            if(a.type == ActJumpTo) {
                static_cast<Audio::PositionalController&>(*e.controller).Move(target);
                e.shadow.Jump(target);
            }
            break;
            
        case KindAdvanced: {
            auto &c = static_cast<Audio::AdvancedPositionalController&>(*e.controller);
            
            switch(a.type) {
            case ActStartMoving:
                c.Move(target, a.speed, a.accel);
                e.shadow.StartMoving(target, a.speed, a.accel);
                break;
            case ActStopMoving:
                c.SetVelocity(Geometry::Point3D{});
                e.shadow.SetVelocity({});
                break;
            case ActJumpTo:
                c.SetVelocity(Geometry::Point3D{});
                c.Move(target);
                e.shadow.Jump(target);
                break;
            }
            break;
        }
        }
    };
    
    // -------------------------------------------------------------------------- drawing
    
    auto toscreen = [&](Geometry::Point3D p) {
        float zoom = sc.settings.mapzoom;
        
        return Geometry::Pointf(mapbmp.GetWidth() / 2.f + p.X * zoom, mapbmp.GetHeight() / 2.f - p.Y * zoom);
    };
    
    //top down perspective, camera is 10 units above the ground, higher objects appear larger
    auto radiusof = [&](float z) {
        float scale = 10.f / std::max(1.f, 10.f - z);
        
        return std::clamp(sc.settings.mapzoom * 0.4f * scale, 3.f, 40.f);
    };
    
    auto draw = [&] {
        using namespace CGI;
        namespace Color = Graphics::Color;
        
        Graphics::RGBA bg = Graphics::RGBAf(0.1f, 0.11f, 0.13f, 1.f);
        mapbmp.ForAllPixels([&](int x, int y) { mapbmp.SetRGBAAt(x, y, bg); });
        
        auto line = [&](Geometry::Pointf a, Geometry::Pointf b, Graphics::RGBAf col, float width = 1.5f) {
            Geometry::PointList<> pl;
            pl.Push(a);
            pl.Push(b);
            
            DrawLines<2>(mapbmp, pl, width, SolidFill<>(col));
        };
        
        auto listenerloc = state == SimState::Stopped ? initialloc(sc.entities[0]) : listener.GetLocation();
        
        //distance rings every 5 units around the listener
        for(int r = 5; r <= 30; r += 5) 
            Circle<2>(mapbmp, toscreen(listenerloc), sc.settings.mapzoom * r, 1.f, SolidFill<>(Graphics::RGBAf(1.f, 1.f, 1.f, 0.12f)));
        
        bool vectors = sc.settings.showvectors;
        
        for(int i = 0; i < (int)sc.entities.size(); i++) {
            auto &e = sc.entities[i];
            
            if(e.data.kind == KindBasic)
                continue;
            
            Graphics::RGBAf col(e.data.r, e.data.g, e.data.b, 1.f);
            bool running = state != SimState::Stopped;
            
            Geometry::Point3D loc = initialloc(e), vel, target;
            bool hastarget = false;
            float rot = ToRad(e.data.rotation);
            
            if(running) {
                if(e.data.kind == KindListener) {
                    loc = listener.GetLocation();
                    vel = listener.GetVelocity();
                    target = listener.GetTargetLocation();
                    hastarget = listener.HasTargetLocation();
                    rot = listener.GetRotation();
                }
                else if(e.data.kind == KindPositional) {
                    loc = static_cast<Audio::PositionalController&>(*e.controller).GetLocation();
                }
                else if(e.data.kind == KindAdvanced) {
                    auto &c = static_cast<Audio::AdvancedPositionalController&>(*e.controller);
                    loc = c.GetLocation();
                    vel = c.GetVelocity();
                    target = c.GetTargetLocation();
                    hastarget = c.HasTargetLocation();
                }
            }
            
            auto pos = toscreen(loc);
            float radius = radiusof(loc.Z);
            
            //expected position
            if(running) {
                auto exp = toscreen(e.shadow.loc);
                
                Circle<2>(mapbmp, exp, radiusof(e.shadow.loc.Z) + 3, 1.5f, SolidFill<>(Graphics::RGBAf(col.R, col.G, col.B, 0.7f)));
                
                if(vectors) 
                    line(exp, toscreen(e.shadow.loc + e.shadow.vel), Graphics::RGBAf(col.R, col.G, col.B, 0.4f), 1.f);
            }
            
            Circle<2>(mapbmp, pos, radius, SolidFill<>(col));
            
            if(i == selent)
                Circle<2>(mapbmp, pos, radius + 6, 2.f, SolidFill<>(Graphics::RGBAf(1.f, 1.f, 0.3f, 1.f)));
            
            if(e.data.kind == KindListener) {
                //facing direction and ears
                Geometry::Pointf dir(-std::sin(rot), std::cos(rot));
                line(pos, pos + Geometry::Pointf(dir.X, -dir.Y) * (radius + 14), Graphics::RGBAf(1.f, 1.f, 1.f, 1.f), 2.f);
                
                Geometry::Pointf side(std::cos(rot), std::sin(rot));
                float ear = std::max(env.GetHeadRadius() * sc.settings.mapzoom, 2.f);
                Circle<2>(mapbmp, pos - Geometry::Pointf(side.X, -side.Y) * ear, 2.f, SolidFill<>(Graphics::RGBAf(1.f, 0.3f, 0.3f, 1.f)));
                Circle<2>(mapbmp, pos + Geometry::Pointf(side.X, -side.Y) * ear, 2.f, SolidFill<>(Graphics::RGBAf(0.3f, 1.f, 0.3f, 1.f)));
            }
            
            if(running && vectors) {
                line(pos, toscreen(loc + vel), Graphics::RGBAf(1.f, 1.f, 1.f, 0.8f));
                
                if(hastarget) {
                    auto tp = toscreen(target);
                    line(pos, tp, Graphics::RGBAf(col.R, col.G, col.B, 0.35f), 1.f);
                    Circle<2>(mapbmp, tp, 4.f, 1.5f, SolidFill<>(Graphics::RGBAf(col.R, col.G, col.B, 0.8f)));
                }
            }
        }
        
        mapbmp.Prepare();
        mapgfx.Clear();
        mapbmp.Draw(mapgfx, 0, 0);
    };
    
    // -------------------------------------------------------------------------- events
    
    auto selectscenario = [&](int index) {
        if(index < 0 || index >= (int)scenarionames.size())
            return;
        
        if(state != SimState::Stopped)
            stopsimulation();
        
        Scenario loaded;
        if(LoadScenario(ScenarioDirectory() / (scenarionames[index] + ".json"), loaded)) {
            sc = std::move(loaded);
            selent = 0;
            selact = -1;
            
            for(auto &e : sc.entities) 
                e.shadow.Reset(initialloc(e), ToRad(e.data.rotation));
            
            refreshall();
        }
    };
    
    scenariolist.ChangedEvent.Register([&](long index) {
        if(updating) return;
        
        selectscenario((int)index);
    });
    
    entitylist.ChangedEvent.Register([&](long index) {
        if(updating) return;
        
        selent = (int)index;
        selact = -1;
        refreshactions();
        refreshfields();
    });
    
    actionlist.ChangedEvent.Register([&](long index) {
        if(updating) return;
        
        selact = (int)index;
        refreshfields();
    });
    
    newscenario.ClickEvent.Register([&] {
        if(state != SimState::Stopped)
            stopsimulation();
        
        int n = 1;
        while(fs::exists(ScenarioDirectory() / ("scenario_" + std::to_string(n) + ".json")))
            n++;
        
        sc = NewScenario("scenario_" + std::to_string(n));
        selent = 0;
        selact = -1;
        
        refreshall();
    });
    
    savescenario.ClickEvent.Register([&] {
        SaveScenario(sc);
        refreshscenarios();
    });
    
    deletescenario.ClickEvent.Register([&] {
        std::error_code ec;
        fs::remove(ScenarioDirectory() / (sc.name + ".json"), ec);
        
        refreshscenarios();
    });
    
    auto addentity = [&](EntityKind kind) {
        Entity e;
        e.data.kind = kind;
        e.data.name = String::From(kind) + " " + std::to_string(sc.entities.size());
        
        //spread colors out
        static const float colors[][3] = {{1, 0.4f, 0.4f}, {0.4f, 1, 0.5f}, {0.4f, 0.6f, 1}, {1, 0.9f, 0.3f}, {1, 0.5f, 1}, {0.4f, 1, 1}};
        auto &c = colors[sc.entities.size() % 6];
        e.data.r = c[0]; e.data.g = c[1]; e.data.b = c[2];
        e.data.y = 5.f;
        
        sc.entities.push_back(std::move(e));
        selent = (int)sc.entities.size() - 1;
        selact = -1;
        
        refreshentities();
        refreshactions();
        refreshfields();
    };
    
    addbasic.ClickEvent.Register([&] { addentity(KindBasic); });
    addpositional.ClickEvent.Register([&] { addentity(KindPositional); });
    addadvanced.ClickEvent.Register([&] { addentity(KindAdvanced); });
    
    deleteentity.ClickEvent.Register([&] {
        if(selent <= 0 || selent >= (int)sc.entities.size()) //listener cannot be deleted
            return;
        
        sc.entities.erase(sc.entities.begin() + selent);
        selact = -1;
        
        refreshentities();
        refreshactions();
        refreshfields();
    });
    
    addaction.ClickEvent.Register([&] {
        auto e = currententity();
        if(!e)
            return;
        
        ActionData a;
        
        //first action type that is allowed for this entity
        for(int t = ActPlaySine; t <= ActSnapRotation; t++) {
            if(IsAllowed(e->data.kind, t)) {
                a.type = t;
                break;
            }
        }
        
        a.x = e->data.x;
        a.y = e->data.y;
        a.z = e->data.z;
        
        if(!e->actions.empty())
            a.time = e->actions.back().time + 1.f;
        
        e->actions.push_back(a);
        sortactions(e->actions);
        
        selact = (int)(std::find_if(e->actions.begin(), e->actions.end(), [&](const ActionData &o) { return o.time == a.time && o.type == a.type; }) - e->actions.begin());
        
        refreshactions();
        refreshfields();
    });
    
    deleteaction.ClickEvent.Register([&] {
        auto e = currententity();
        if(!e || selact < 0 || selact >= (int)e->actions.size())
            return;
        
        e->actions.erase(e->actions.begin() + selact);
        
        refreshactions();
        refreshfields();
    });
    
    entityname.ChangedEvent.Register([&] {
        if(updating) return;
        
        auto e = currententity();
        if(e) {
            e->data.name = entityname.Get();
            refreshlists();
        }
    });
    
    entitycolor.ChangedEvent.Register([&] {
        if(updating) return;
        
        auto e = currententity();
        if(e) {
            auto c = entitycolor.Get();
            e->data.r = c.R; e->data.g = c.G; e->data.b = c.B;
        }
    });
    
    actiontype.ChangedEvent.Register([&](long index) {
        if(updating) return;
        
        auto a = currentaction();
        auto e = currententity();
        if(a && e && index >= 0) {
            //reject types that do not make sense for the entity
            if(!IsAllowed(e->data.kind, (int)index)) {
                updating = true;
                actiontype = (ActionType)a->type;
                updating = false;
                
                return;
            }
            
            a->type = (int)index;
            refreshlists();
        }
    });
    
    showvectors.ChangedEvent.Register([&](bool value) {
        if(updating) return;
        
        sc.settings.showvectors = value;
    });
    
    startbtn.ClickEvent.Register([&] {
        if(state != SimState::Stopped)
            stopsimulation();
        
        startsimulation();
    });
    
    pausebtn.ClickEvent.Register([&] {
        if(state == SimState::Running) {
            for(auto &e : sc.entities) {
                if(e.controller && e.controller->HasData())
                    e.controller->Pause();
            }
            
            Animation::Governor::Default().Activate();
            
            state = SimState::Paused;
            pausebtn.Text = "Resume";
        }
        else if(state == SimState::Paused) {
            for(auto &e : sc.entities) {
                if(e.controller && e.controller->HasData())
                    e.controller->Play();
            }
            
            simgov.SetTimeMultiplier(sc.settings.simspeed);
            simgov.Activate();
            
            state = SimState::Running;
            pausebtn.Text = "Pause";
        }
    });
    
    resetbtn.ClickEvent.Register([&] {
        stopsimulation();
        pausebtn.Text = "Pause";
    });
    
    //select entities from the map
    mapinput.SetClick(std::function<void(Geometry::Point)>([&](Geometry::Point pt) {
        int best = -1;
        float bestdist = 20.f;
        
        for(int i = 0; i < (int)sc.entities.size(); i++) {
            auto &e = sc.entities[i];
            if(e.data.kind == KindBasic)
                continue;
            
            auto p = toscreen(initialloc(e));
            if(state != SimState::Stopped)
                p = toscreen(e.shadow.loc);
            
            float d = (p - Geometry::Pointf(pt)).Distance();
            if(d < bestdist) {
                best = i;
                bestdist = d;
            }
        }
        
        if(best >= 0) {
            selent = best;
            selact = -1;
            
            refreshentities();
            refreshactions();
            refreshfields();
        }
    }));
    
    // -------------------------------------------------------------------------- frame update
    
    BeforeFrameEvent.Register([&] {
        float dt = Time::DeltaTime() / 1000.f;
        
        if(state == SimState::Running) {
            float sdt = dt * sc.settings.simspeed;
            simtime += sdt;
            
            for(auto &e : sc.entities) {
                while(e.next < e.sorted.size() && e.sorted[e.next].time <= simtime) 
                    execute(e, e.sorted[e.next++]);
                
                e.shadow.Step(sdt);
            }
            
            if(simtime >= sc.settings.timelimit) {
                stopsimulation();
                pausebtn.Text = "Pause";
            }
        }
        
        std::stringstream ss;
        ss.precision(2);
        ss << std::fixed << "t = " << simtime << " s / " << sc.settings.timelimit << " s   (" 
           << (state == SimState::Stopped ? "stopped" : state == SimState::Running ? "running" : "paused") << ")";
        timelabel.Text = ss.str();
        
        draw();
    });
    
    refreshall();
    
    app.wind.Run();
    
    stopsimulation();
    
    return 0;
}
