#include "GraphicsHelper.h"

#include <Gorgon/Animation.h>
#include <Gorgon/Audio.h>
#include <Gorgon/Audio/Controllers.h>
#include <Gorgon/Audio/PositionalControllers.h>
#include <Gorgon/Audio/Environment.h>
#include <Gorgon/Audio/Synth.h>
#include <Gorgon/Containers/Wave.h>
#include <Gorgon/Multimedia/Wave.h>
#include <Gorgon/Multimedia/AudioStream.h>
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
#include <Gorgon/Widgets/Panel.h>
#include <Gorgon/Widgets/Textbox.h>
#include <Gorgon/UI/Dialog.h>
#include <Gorgon/UI/Organizers/Flow.h>
#include <Gorgon/UI/Window.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <deque>
#include <filesystem>
#include <fstream>
#include <functional>
#include <limits>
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
namespace fs = std::filesystem;
using Encoding::JSON;

// ----------------------------------------------------------------------------------------------
// Data model
// ----------------------------------------------------------------------------------------------

enum EntityKind {
    KindListener,
    KindBasic,
    KindPositional
};

DefineEnumStrings(EntityKind, {
    {KindListener,   "Listener"},
    {KindBasic,      "Basic"},
    {KindPositional, "Positional"}
});

enum ActionType {
    ActPlayNotes,
    ActStopPlaying,
    ActStartMoving,
    ActStopMoving,
    ActJumpTo,
    ActRotateTo,
    ActStopRotating,
    ActSnapRotation
};

DefineEnumStrings(ActionType, {
    {ActPlayNotes,       "Play notes"},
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
    bool  streamaudio       = false;

    DefineStructMembers(SettingsData, unitspermeter, speedofsound, attenuation, maxdistance, headradius, 
        nonblocked, auricleangle, recordingdistance, microstep, simspeed, timelimit, mapzoom, showvectors, streamaudio)
};

/// A single timed action. Only the fields relevant to the type are used. Angles are in degrees.
struct ActionData {
    float       time     = 0.f;  //seconds, start time
    int         type     = ActPlayNotes;
    std::string notes    = "T120 O4 C4 E4 G4 O5 C4";
    float       volume   = 0.5f;
    float       x        = 0.f;
    float       y        = 0.f;
    float       z        = 0.f;
    float       speed    = 1.f;
    float       accel    = 5.f;
    float       angle    = 0.f;
    float       rotspeed = 90.f;
    float       rotaccel = 0.f;

    DefineStructMembers(ActionData, time, type, notes, volume, x, y, z, speed, accel, angle,
        rotspeed, rotaccel)
};

/// Persistent part of an entity. The action list is stored next to this in JSON.
struct EntityData {
    std::string name;
    int   kind = KindPositional;
    float r = 1.f, g = 1.f, b = 1.f;
    float x = 0.f, y = 0.f, z = 0.f;
    float rotation = 0.f; //degrees, listener only

    DefineStructMembers(EntityData, name, kind, r, g, b, x, y, z, rotation)
};

/// Returns whether the given action type makes sense for the given entity kind
bool IsAllowed(int kind, int type) {
    switch(type) {
    case ActPlayNotes:
    case ActStopPlaying:
        return kind != KindListener;
    case ActStartMoving:
    case ActStopMoving:
        return kind == KindListener || kind == KindPositional;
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
    float maxspeed  = 0;
    float accel     = 0;
    
    float rot = 0, rvel = 0, trvel = 0, rtarget = 0, maxrvel = 0, racc = 0;
    bool  hasrtarget = false;
    
    void Reset(Geometry::Point3D l, float r) {
        *this = Shadow();
        loc = l;
        rot = NormalizeAngle(r);
    }
    
    void Jump(Geometry::Point3D l) {
        loc = l; vel = {}; tvel = {}; maxspeed = 0; hastarget = false;
    }
    
    void SetVelocity(Geometry::Point3D v) {
        vel = v; tvel = v; maxspeed = 0; hastarget = false;
    }
    
    void StartMoving(Geometry::Point3D t, float speed, float acc) {
        accel = acc;
        maxspeed = std::max(0.f, speed);
        auto d = t - loc;
        auto dist = d.Distance();
        tvel = dist > 0 ? d * (maxspeed / dist) : Geometry::Point3D{};
        target = t;
        hastarget = true;
    }
    
    void Snap(float r) {
        rot = NormalizeAngle(r); rvel = 0; trvel = 0; maxrvel = 0; hasrtarget = false;
    }
    
    void RotateTo(float t, float speed, float acc) {
        racc = acc;
        maxrvel = std::abs(speed);
        auto diff = NormalizeAngle(t - rot);
        trvel = diff > 0 ? maxrvel : (diff < 0 ? -maxrvel : 0.f);
        rtarget = NormalizeAngle(t);
        hasrtarget = true;
    }
    
    void StopRotating() {
        rvel = 0; trvel = 0; maxrvel = 0; hasrtarget = false;
    }
    
    void Step(float seconds) {
        auto remaining = target - loc;
        if(hastarget) {
            auto dist = remaining.Distance();
            float desired_speed = maxspeed;
            if(accel > 0 && dist > 0)
                desired_speed = std::min(desired_speed, std::sqrt(2.f * accel * dist));
            tvel = dist > 0 ? remaining * (desired_speed / dist) : Geometry::Point3D{};
        }

        auto vd = tvel - vel;
        auto dl = vd.Distance();
        auto mc = accel * seconds;
        if(accel <= 0 || dl <= mc)
            vel = tvel;
        else
            vel += vd * (mc / dl);
        
        auto step     = vel * seconds;
        float rem_sq  = remaining * remaining;
        float step_sq = step * step;
        float dot     = remaining * step;
        if(hastarget && (rem_sq <= 1e-10f || (dot >= rem_sq && dot * dot >= 0.98f * rem_sq * step_sq))) {
            loc = target; vel = {}; tvel = {}; maxspeed = 0; hastarget = false;
        }
        else
            loc = loc + step;
        
        auto rrem = NormalizeAngle(rtarget - rot);
        if(hasrtarget) {
            float desired_rvel = maxrvel;
            if(racc > 0)
                desired_rvel = std::min(desired_rvel, std::sqrt(2.f * racc * std::abs(rrem)));
            trvel = rrem > 0 ? desired_rvel : (rrem < 0 ? -desired_rvel : 0.f);
        }

        auto rd = trvel - rvel;
        auto rmc = racc * seconds;
        if(racc <= 0 || std::abs(rd) <= rmc)
            rvel = trvel;
        else
            rvel += rd > 0 ? rmc : -rmc;
        
        auto rstep = rvel * seconds;
        if(hasrtarget &&
           (rrem == 0.f ||
            (rrem > 0.f && rstep >= rrem) ||
            (rrem < 0.f && rstep <= rrem))) {
            rot = rtarget; rvel = 0; trvel = 0; maxrvel = 0; hasrtarget = false;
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
    std::unique_ptr<Multimedia::Wave>       wave;
    std::unique_ptr<Multimedia::AudioStream> stream;
    std::unique_ptr<Audio::BasicController> controller;
    std::vector<ActionData> sorted;
    size_t next = 0;
    Shadow shadow;

    //pause snapshot
    Geometry::Point3D paused_vel, paused_target;
    float paused_maxspeed = 0.f, paused_accel = 0.f;
    bool  paused_hastarget = false;
    float paused_rotvel = 0.f, paused_rottarget = 0.f, paused_maxrotspeed = 0.f, paused_rotaccel = 0.f;
    bool  paused_hasrottarget = false;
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

bool SaveScenario(const Scenario &sc) {
    try {
        std::error_code ec;
        auto dir = ScenarioDirectory();
        fs::create_directories(dir, ec);
        if(ec) {
            std::cerr << "Cannot create scenario directory " << dir << ": " << ec.message() << std::endl;
            return false;
        }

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
        
        auto path = dir / (sc.name + ".json");
        std::ofstream out(path);
        if(!out.is_open()) {
            std::cerr << "Cannot open " << path << " for writing" << std::endl;
            return false;
        }
        
        out << Encoding::Json.Encode(JSON::Value(std::move(root)), 2);
        out.flush();
        if(!out) {
            std::cerr << "Cannot write " << path << std::endl;
            return false;
        }
        
        out.close();
        if(!out) {
            std::cerr << "Cannot close " << path << std::endl;
            return false;
        }
        
        return true;
    }
    catch(const std::exception &ex) {
        std::cerr << "Cannot save " << sc.name << ": " << ex.what() << std::endl;
        return false;
    }
}

unsigned CurrentSampleRate() {
    return Audio::Current.IsValid() && Audio::Current.GetSampleRate() > 0 ? Audio::Current.GetSampleRate() : 44100;
}

float EffectiveSimSpeed(float simspeed) {
    return std::isfinite(simspeed) ? std::max(0.05f, simspeed) : 1.f;
}

bool TryComputeSampleCount(float timelimit, unsigned rate, float speedmult, unsigned long &size) {
    if(!std::isfinite(timelimit) || timelimit < 0.f || !std::isfinite(speedmult) || speedmult <= 0.f || rate == 0)
        return false;

    double samples = (double(timelimit) / double(speedmult)) * double(rate);
    double max_ul_limit = std::ldexp(1.0, std::numeric_limits<unsigned long>::digits);
    double max_sz_limit = std::ldexp(1.0, std::numeric_limits<std::size_t>::digits) / double(sizeof(float));
    double limit = std::min(max_ul_limit, max_sz_limit);
    if(!std::isfinite(samples) || samples < 0.0 || samples >= limit)
        return false;

    size = static_cast<unsigned long>(samples);
    return true;
}

bool LoadScenario(const fs::path &path, Scenario &sc) {
    try {
        auto root = Encoding::Json.ParseFile(path.string());
        
        Scenario result;
        result.name     = path.stem().string();
        result.settings = root["settings"].ToStruct<SettingsData>();

        if(!std::isfinite(result.settings.simspeed) || result.settings.simspeed <= 0.f) {
            std::cerr << "Cannot load " << path << ": invalid simspeed" << std::endl;
            return false;
        }
        unsigned long samplecount = 0;
        if(!TryComputeSampleCount(result.settings.timelimit, CurrentSampleRate(), EffectiveSimSpeed(result.settings.simspeed), samplecount)) {
            std::cerr << "Cannot load " << path << ": invalid timelimit" << std::endl;
            return false;
        }
        
        for(auto &ev : std::get<JSON::Array>(root["entities"].GetVariant())) {
            Entity e;
            e.data = ev.ToStruct<EntityData>();
            if(e.data.kind > KindPositional)
                e.data.kind = KindPositional;
            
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

/// Renders the audio actions of an entity into a mono wave by synthesizing each Play notes
/// action's GMM string and replicating it for the active duration of that action.
/// Returns false if the entity has no audio actions.
bool RenderAudio(Entity &e, float timelimit, unsigned rate, Multimedia::Wave &target, float speedmult) {
    std::vector<ActionData> events;
    for(auto &a : e.sorted) {
        if(a.type == ActPlayNotes || a.type == ActStopPlaying)
            events.push_back(a);
    }
    
    if(events.empty())
        return false;
    
    unsigned long size = 0;
    if(!TryComputeSampleCount(timelimit, rate, speedmult, size) || size == 0)
        return false;

    Containers::Wave wave(size, rate, {Audio::Channel::Mono});
    if(!wave.RawData()) {
        std::cerr << "Cannot allocate wave buffer for " << size << " samples" << std::endl;
        return false;
    }
    wave.Clear();

    auto time_to_sample = [&](float t) -> size_t {
        double s = (double(t) / double(speedmult)) * double(rate);
        if(s <= 0.0) return 0;
        if(s >= double(size)) return size;
        return static_cast<size_t>(s);
    };

    for(size_t i = 0; i < events.size(); i++) {
        const auto &a = events[i];
        if(a.type != ActPlayNotes)
            continue;

        size_t start_sample = time_to_sample(a.time);
        size_t end_sample   = (i + 1 < events.size()) ? time_to_sample(events[i + 1].time) : size;
        if(start_sample >= end_sample)
            continue;

        Audio::Synth synth;
        try {
            synth.Parse(a.notes);
        }
        catch(const std::exception &ex) {
            std::cerr << "Cannot parse GMM notes \"" << a.notes << "\": " << ex.what() << std::endl;
            continue;
        }

        auto phrase = synth.Render(rate);
        if(phrase.GetSize() == 0 || phrase.GetChannelCount() == 0)
            continue;

        auto dur = synth.CalculateSamples(rate);
        size_t loop_len = (dur.End > 0 && dur.End <= phrase.GetSize()) ? dur.End : phrase.GetSize();
        if(loop_len == 0)
            continue;

        unsigned chcnt = phrase.GetChannelCount();
        float chscale = a.volume / float(chcnt);

        for(size_t rep = start_sample; rep < end_sample; rep += loop_len) {
            size_t count = std::min(phrase.GetSize(), end_sample - rep);
            for(size_t s = 0; s < count; s++) {
                float sample = 0.f;
                for(unsigned c = 0; c < chcnt; c++)
                    sample += phrase(s, c);
                wave(rep + s, 0) += sample * chscale;
            }
        }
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
    bool     scenariosaved = false;
    
    SimState state       = SimState::Stopped;
    float    simtime     = 0;
    float    run_simspeed = 1.f;
    bool     updating    = false;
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
    
    Widgets::Panel leftpanel(Widgets::Registry::Panel_Left);
    UI::Organizers::Flow leftorg;
    leftpanel.AttachOrganizer(leftorg);
    
    Widgets::SimpleListbox<std::string> scenariolist;
    Widgets::Button newscenario("New"), savescenario("Save"), renamescenario("Rename"), deletescenario("Delete");
    
    Widgets::SimpleListbox<std::string> entitylist;
    Widgets::Button addbasic("+Basic"), addpositional("+Pos."), deleteentity("Delete");
    
    Widgets::SimpleListbox<std::string> actionlist;
    Widgets::Button addaction("Add"), deleteaction("Delete");
    
    scenariolist.SetHeight(5_u);
    entitylist.SetHeight(5_u);
    actionlist.SetHeight(8_u);
    
    leftorg << 9 << "Scenarios"
            << 9 << scenariolist
            << 4.5_u << newscenario << 4.5_u << savescenario
            << 4.5_u << renamescenario << 4.5_u << deletescenario
            << 0.5_u << leftorg.Break
            << 9 << "Entities"
            << 9 << entitylist
            << 3 << addbasic << 3 << addpositional << 3 << deleteentity
            << 0.5_u << leftorg.Break
            << 9 << "Actions"
            << 9 << actionlist
            << 4.5_u << addaction << 4.5_u << deleteaction;
    
    // -------------------------------------------------------------------------- widgets: map
    
    Widgets::Layerbox maplayerbox{Widgets::Registry::Layerbox_Regular};
    Graphics::Layer   mapgfx;
    Input::Layer      mapinput;
    maplayerbox.GetLayer().Add(mapgfx);
    maplayerbox.GetLayer().Add(mapinput);
    
    Graphics::Bitmap mapbmp(1, 1, Graphics::ColorMode::RGBA);
    
    // -------------------------------------------------------------------------- widgets: fields
    
    Widgets::Panel rightpanel(Widgets::Registry::Panel_Right);
    UI::Organizers::Flow rightorg;
    rightpanel.AttachOrganizer(rightorg);
    
    struct Field {
        Widgets::Numberbox box;
        std::function<float()> get;
        std::function<void(float)> set;
    };
    
    std::deque<Field> fields;
    
    std::function<void()> refreshlists;
    
    auto addfield = [&](const std::string &name, std::function<float()> get, std::function<void(float)> set) {
        auto &f = fields.emplace_back();
        f.get = get;
        f.set = set;
        
        rightorg << 5 << name << 3 << f.box;
        
        f.box.ChangedEvent.Register([&f, &updating, &refreshlists] {
            if(updating)
                return;
            
            f.set((float)f.box);
            
            refreshlists();
        });
        
        return &f;
    };
    
    // entity properties
    Widgets::Textbox entityname;
    Widgets::ColorPicker entitycolor;
    
    rightorg << 16 << "Selected entity"
             << 3 << "Name" << 6 << entityname << 3 << "Color" << 4 << entitycolor;
    
    auto ent = [&]() -> EntityData & {
        static EntityData dummy;
        auto e = currententity();
        return e ? e->data : dummy;
    };
    
    addfield("X",                 [&] { return ent().x; },        [&](float v) { ent().x = v; });
    addfield("Y",                 [&] { return ent().y; },        [&](float v) { ent().y = v; });
    addfield("Z",                 [&] { return ent().z; },        [&](float v) { ent().z = v; });
    addfield("Rotation \xC2\xB0", [&] { return ent().rotation; }, [&](float v) { ent().rotation = v; });
    
    // action properties
    auto act = [&]() -> ActionData & {
        static ActionData dummy;
        auto a = currentaction();
        return a ? *a : dummy;
    };
    
    Widgets::DropdownList<ActionType> actiontype(begin(Enumerate<ActionType>()), end(Enumerate<ActionType>()));
    Widgets::Textbox actionnotes;
    
    rightorg << 0.5_u << rightorg.Break
             << 16 << "Selected action (angles in degrees)"
             << 10 << actiontype << rightorg.Break
             << 5 << "Notes (GMM)" << 11 << actionnotes << rightorg.Break;
    
    addfield("Start time (s)", [&] { return act().time; },      [&](float v) { act().time = v; });
    addfield("Volume",         [&] { return act().volume; },    [&](float v) { act().volume = v; });
    addfield("Target X",       [&] { return act().x; },         [&](float v) { act().x = v; });
    addfield("Target Y",       [&] { return act().y; },         [&](float v) { act().y = v; });
    addfield("Target Z",       [&] { return act().z; },         [&](float v) { act().z = v; });
    addfield("Speed",          [&] { return act().speed; },     [&](float v) { act().speed = v; });
    addfield("Acceleration",   [&] { return act().accel; },     [&](float v) { act().accel = v; });
    addfield("Angle",          [&] { return act().angle; },     [&](float v) { act().angle = v; });
    addfield("Rot. speed",     [&] { return act().rotspeed; },  [&](float v) { act().rotspeed = v; });
    addfield("Rot. accel.",    [&] { return act().rotaccel; },  [&](float v) { act().rotaccel = v; });
    
    // global settings
    auto &s = sc.settings; //reference stays valid, scenario is assigned member-wise, never replaced
    (void)s;
    
    auto set = [&]() -> SettingsData & { return sc.settings; };
    
    rightorg << 0.5_u << rightorg.Break
             << 16 << "Global settings";
    
    addfield("Units / meter",  [&] { return set().unitspermeter; },     [&](float v) { set().unitspermeter = v; });
    addfield("Speed of sound", [&] { return set().speedofsound; },      [&](float v) { set().speedofsound = v; });
    addfield("Attenuation",    [&] { return set().attenuation; },       [&](float v) { set().attenuation = v; });
    addfield("Max distance",   [&] { return set().maxdistance; },       [&](float v) { set().maxdistance = v; });
    addfield("Head radius",    [&] { return set().headradius; },        [&](float v) { set().headradius = v; });
    addfield("Non blocked",    [&] { return set().nonblocked; },        [&](float v) { set().nonblocked = v; });
    addfield("Auricle angle",  [&] { return set().auricleangle; },      [&](float v) { set().auricleangle = v; });
    addfield("Rec. distance",  [&] { return set().recordingdistance; }, [&](float v) { set().recordingdistance = v; });
    addfield("Microstep (s)",  [&] { return set().microstep; },         [&](float v) { set().microstep = v; });
    Field *simspeedfield = addfield("Sim. speed", [&] { return set().simspeed; }, [&](float v) {
        if(state == SimState::Stopped)
            set().simspeed = v;
    });
    addfield("Time limit (s)", [&] { return set().timelimit; },         [&](float v) {
        unsigned long dummy = 0;
        if(TryComputeSampleCount(v, CurrentSampleRate(), EffectiveSimSpeed(set().simspeed), dummy))
            set().timelimit = v;
    });
    addfield("Map zoom (px)",  [&] { return set().mapzoom; },           [&](float v) { set().mapzoom = std::max(v, 1.f); });
    
    Widgets::Checkbox showvectors("Show movement vectors");
    Widgets::Checkbox streamaudio("Stream audio (WAV)");
    
    // simulation controls
    Widgets::Button startbtn("Start"), pausebtn("Pause"), resetbtn("Reset");
    
    Widgets::Label timelabel("t = 0.00 s");
    
    rightorg << 16 << showvectors
             << 16 << streamaudio
             << 0.5_u << rightorg.Break
             << rightorg.Center << 5 << startbtn << 5 << pausebtn << 5 << resetbtn << rightorg.Break
             << rightorg.Left
             << 16 << timelabel
             << 16 << "Solid = read back from audio system."
             << 16 << "Hollow ring = expected motion.";

    app.wind.Add(leftpanel);
    app.wind.Add(maplayerbox);
    app.wind.Add(rightpanel);

    leftpanel.EnableScroll(true, false);
    rightpanel.EnableScroll(true, false);

    auto layout = [&] {
        auto wsz    = app.wind.GetInteriorSize();
        int  sp     = app.wind.GetSpacing();
        int  minmap = app.wind.GetUnitSize(6);

        leftpanel.Move(0, 0);
        leftpanel.Resize({9_u, UI::Pixels(wsz.Height)}, {true, false});

        rightpanel.Resize({16_u, UI::Pixels(wsz.Height)}, {true, false});
        int leftw  = leftpanel.GetCurrentWidth();
        int rightw = rightpanel.GetCurrentWidth();
        int rightx = std::max(leftw + sp * 2 + minmap, wsz.Width - rightw);
        rightpanel.Move(UI::Pixels(rightx, 0));

        leftorg.Reorganize();
        rightorg.Reorganize();

        int mapx = leftw + sp;
        int mapw = std::max(minmap, rightx - mapx - sp);
        int maph = std::max(minmap, wsz.Height - sp * 2);
        maplayerbox.Move(UI::Pixels(mapx, sp));
        maplayerbox.Resize(UI::Pixels(mapw, maph));
        maplayerbox.Refresh();

        auto isz = maplayerbox.GetLayer().GetSize();
        int  bw  = std::max(1, isz.Width  > 0 ? isz.Width  : mapw - 8);
        int  bh  = std::max(1, isz.Height > 0 ? isz.Height : maph - 8);
        if(mapbmp.GetWidth() != bw || mapbmp.GetHeight() != bh)
            mapbmp.Resize(bw, bh, Graphics::ColorMode::RGBA);
    };

    layout();
    app.wind.ResizedEvent.Register([&] { layout(); });
    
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
        if(a) {
            actiontype  = (ActionType)a->type;
            actionnotes = a->notes;
        }
        else {
            actionnotes = "";
        }
        
        showvectors = sc.settings.showvectors;
        streamaudio = sc.settings.streamaudio;
        
        updating = false;
    };
    
    //refreshes only the texts, used while typing in fields
    refreshlists = [&] {
        updating = true;
        
        for(int i = 0; i < (int)sc.entities.size() && i < entitylist.GetCount(); i++)
            entitylist[i] = entitytext(sc.entities[i]);
        entitylist.Refresh();
        
        auto e = currententity();
        if(e) {
            for(int i = 0; i < (int)e->actions.size() && i < actionlist.GetCount(); i++)
                actionlist[i] = actiontext(e->actions[i]);
            actionlist.Refresh();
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
            e.stream.reset();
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
        pausebtn.Text = "Pause";
        simspeedfield->box.Enable();
    };
    
    auto execute = [&](Entity &e, const ActionData &a) {
        Geometry::Point3D target(a.x, a.y, a.z);
        float sp_scale  = run_simspeed;
        float acc_scale = run_simspeed * run_simspeed;
        
        switch(e.data.kind) {
        case KindListener:
            switch(a.type) {
            case ActStartMoving:
                listener.Move(target, a.speed * sp_scale, a.accel * acc_scale);
                e.shadow.StartMoving(target, a.speed * sp_scale, a.accel * acc_scale);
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
                listener.Rotate(ToRad(a.angle), ToRad(a.rotspeed) * sp_scale, ToRad(a.rotaccel) * acc_scale);
                e.shadow.RotateTo(ToRad(a.angle), ToRad(a.rotspeed) * sp_scale, ToRad(a.rotaccel) * acc_scale);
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
            
        case KindPositional: {
            auto &c = static_cast<Audio::PositionalController&>(*e.controller);
            
            switch(a.type) {
            case ActStartMoving:
                c.Move(target, a.speed * sp_scale, a.accel * acc_scale);
                e.shadow.StartMoving(target, a.speed * sp_scale, a.accel * acc_scale);
                break;
            case ActStopMoving:
                c.SetVelocity(Geometry::Point3D{});
                e.shadow.SetVelocity({});
                break;
            case ActJumpTo:
                c.Move(target);
                e.shadow.Jump(target);
                break;
            }
            break;
        }
        }
    };
    
    auto startsimulation = [&] {
        auto &st = sc.settings;
        float speed = EffectiveSimSpeed(st.simspeed);
        unsigned rate = CurrentSampleRate();
        unsigned long samplecount = 0;
        if(!TryComputeSampleCount(st.timelimit, rate, speed, samplecount)) {
            UI::ShowMessage("Invalid Time Limit", "Time limit is invalid or too large for the current sample rate and simulation speed.");
            return;
        }
        run_simspeed = speed;
        
        env.SetUnitsPerMeter(st.unitspermeter);
        env.SetSpeedOfSound(st.speedofsound);
        env.SetAttuniationFactor(st.attenuation);
        env.SetMaxDistance(st.maxdistance);
        env.SetHeadRadius(st.headradius);
        env.SetNonBlocked(st.nonblocked);
        env.SetAuricleAngle(st.auricleangle);
        env.SetRecordingDistance(st.recordingdistance);
        env.SetMicrostepDuration(st.microstep);
        
        for(auto &e : sc.entities) {
            e.sorted = e.actions;
            sortactions(e.sorted);
            e.next = 0;
            e.shadow.Reset(initialloc(e), ToRad(e.data.rotation));
            
            if(e.data.kind == KindListener)
                continue;
            
            e.wave = std::make_unique<Multimedia::Wave>();
            bool hasaudio = RenderAudio(e, st.timelimit, rate, *e.wave, run_simspeed);
            
            switch(e.data.kind) {
            case KindBasic:
                e.controller = std::make_unique<Audio::BasicController>();
                break;
            case KindPositional:
                e.controller = std::make_unique<Audio::PositionalController>();
                static_cast<Audio::PositionalController&>(*e.controller).Move(initialloc(e));
                break;
            }
            
            if(hasaudio) {
                if(st.streamaudio) {
                    auto *ss = new std::stringstream(std::ios::in | std::ios::out | std::ios::binary);
                    e.wave->GetData().ExportWav(*ss, 16);
                    ss->seekg(0);
                    e.stream = std::make_unique<Multimedia::AudioStream>(4096);
                    if(e.stream->StreamWav(*ss, true)) {
                        e.controller->SetData(*e.stream);
                    }
                    else {
                        e.stream.reset();
                        e.controller->SetData(*e.wave);
                    }
                }
                else {
                    e.controller->SetData(*e.wave);
                }
            }
        }
        
        auto &l = sc.entities[0];
        listener.Move(initialloc(l));
        listener.Rotate(ToRad(l.data.rotation));
        
        simtime = 0;
        
        for(auto &e : sc.entities) {
            while(e.next < e.sorted.size() && e.sorted[e.next].time <= 0.f)
                execute(e, e.sorted[e.next++]);
        }
        
        for(auto &e : sc.entities) {
            if(e.controller && e.controller->HasData())
                e.controller->Play();
        }
        
        simgov.SetTimeMultiplier(run_simspeed);
        simgov.Activate();
        
        state = SimState::Running;
        startbtn.Text = "Restart";
        simspeedfield->box.Disable();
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
                else if(e.data.kind == KindPositional && e.controller) {
                    auto &c = static_cast<Audio::PositionalController&>(*e.controller);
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
            scenariosaved = true;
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

    auto validscenarioname = [&](const std::string &name) {
        if(name.empty() || name == "." || name == "..")
            return false;
        if(name.find_first_of("/\\:*?\"<>|") != std::string::npos)
            return false;
        if(scenariosaved && name == sc.name)
            return true;
        std::error_code ec;
        return !fs::exists(ScenarioDirectory() / (name + ".json"), ec) && !ec;
    };
    
    newscenario.ClickEvent.Register([&] {
        if(state != SimState::Stopped)
            stopsimulation();
        
        int n = 1;
        while(fs::exists(ScenarioDirectory() / ("scenario_" + std::to_string(n) + ".json")))
            n++;
        
        sc = NewScenario("scenario_" + std::to_string(n));
        scenariosaved = false;
        selent = 0;
        selact = -1;
        
        refreshall();
    });
    
    savescenario.ClickEvent.Register([&] {
        if(!scenariosaved) {
            UI::Input<std::string>(
                "Save Scenario",
                "Enter a name for this scenario:",
                "Name:",
                [&](const std::string &name) {
                    if(!validscenarioname(name)) {
                        UI::ShowMessage("Save Failed", "Scenario '" + name + "' already exists or is invalid.");
                        return;
                    }
                    std::string oldname = sc.name;
                    sc.name = name;
                    if(SaveScenario(sc)) {
                        scenariosaved = true;
                        refreshscenarios();
                    }
                    else {
                        sc.name = oldname;
                        UI::ShowMessage("Save Failed", "Could not save scenario '" + name + "'.");
                    }
                },
                sc.name,
                validscenarioname,
                UI::CloseOption::Cancel
            );
        }
        else {
            if(SaveScenario(sc))
                refreshscenarios();
            else
                UI::ShowMessage("Save Failed", "Could not save scenario '" + sc.name + "'.");
        }
    });

    renamescenario.ClickEvent.Register([&] {
        UI::Input<std::string>(
            "Rename Scenario",
            "Enter a new name for this scenario:",
            "Name:",
            [&](const std::string &newname) {
                if(newname == sc.name)
                    return;
                if(!validscenarioname(newname)) {
                    UI::ShowMessage("Rename Failed", "Scenario '" + newname + "' already exists or is invalid.");
                    return;
                }

                std::string oldname = sc.name;
                sc.name = newname;

                if(scenariosaved) {
                    if(!SaveScenario(sc)) {
                        sc.name = oldname;
                        UI::ShowMessage("Rename Failed", "Could not save scenario '" + newname + "'.");
                        return;
                    }
                    std::error_code ec;
                    fs::remove(ScenarioDirectory() / (oldname + ".json"), ec);
                    if(ec)
                        UI::ShowMessage("Rename Warning", "Saved '" + newname + "', but could not remove '" + oldname + ".json': " + ec.message());
                }

                refreshscenarios();
            },
            sc.name,
            validscenarioname,
            UI::CloseOption::Cancel
        );
    });
    
    deletescenario.ClickEvent.Register([&] {
        if(scenariosaved) {
            std::error_code ec;
            fs::remove(ScenarioDirectory() / (sc.name + ".json"), ec);
            scenariosaved = false;
        }
        
        refreshscenarios();
    });
    
    auto addentity = [&](EntityKind kind) {
        if(state != SimState::Stopped)
            stopsimulation();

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
    
    deleteentity.ClickEvent.Register([&] {
        if(selent <= 0 || selent >= (int)sc.entities.size()) //listener cannot be deleted
            return;

        if(state != SimState::Stopped)
            stopsimulation();
        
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
        for(int t = ActPlayNotes; t <= ActSnapRotation; t++) {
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

    actionnotes.ChangedEvent.Register([&] {
        if(updating) return;

        auto a = currentaction();
        if(a)
            a->notes = actionnotes.Get();
    });
    
    showvectors.ChangedEvent.Register([&](bool value) {
        if(updating) return;
        
        sc.settings.showvectors = value;
    });

    streamaudio.ChangedEvent.Register([&](bool value) {
        if(updating) return;

        sc.settings.streamaudio = value;
    });
    
    startbtn.ClickEvent.Register([&] {
        if(state != SimState::Stopped)
            stopsimulation();
        
        startsimulation();
    });
    
    pausebtn.ClickEvent.Register([&] {
        if(state == SimState::Running) {
            for(auto &e : sc.entities) {
                if(e.data.kind == KindListener) {
                    e.paused_vel          = listener.GetVelocity();
                    e.paused_target       = listener.GetTargetLocation();
                    e.paused_maxspeed     = e.shadow.maxspeed;
                    e.paused_accel        = listener.GetAcceleration();
                    e.paused_hastarget    = listener.HasTargetLocation();
                    e.paused_rotvel       = listener.GetRotationalSpeed();
                    e.paused_rottarget    = listener.GetTargetRotation();
                    e.paused_maxrotspeed  = e.shadow.maxrvel;
                    e.paused_rotaccel     = listener.GetRotationalAcceleration();
                    e.paused_hasrottarget = listener.HasTargetRotation();
                    listener.SetVelocity(Geometry::Point3D{});
                    listener.SetRotationalSpeed(0);
                }
                else if(e.data.kind == KindPositional && e.controller) {
                    auto &c = static_cast<Audio::PositionalController&>(*e.controller);
                    e.paused_vel       = c.GetVelocity();
                    e.paused_target    = c.GetTargetLocation();
                    e.paused_maxspeed  = e.shadow.maxspeed;
                    e.paused_accel     = c.GetAcceleration();
                    e.paused_hastarget = c.HasTargetLocation();
                    c.SetVelocity(Geometry::Point3D{});
                }

                if(e.controller && e.controller->HasData())
                    e.controller->Pause();
            }
            
            Animation::Governor::Default().Activate();
            
            state = SimState::Paused;
            pausebtn.Text = "Resume";
        }
        else if(state == SimState::Paused) {
            for(auto &e : sc.entities) {
                if(e.data.kind == KindListener) {
                    listener.SetVelocity(e.paused_vel);
                    if(e.paused_hastarget)
                        listener.Move(e.paused_target, e.paused_maxspeed, e.paused_accel);
                    listener.SetRotationalSpeed(e.paused_rotvel);
                    if(e.paused_hasrottarget)
                        listener.Rotate(e.paused_rottarget, e.paused_maxrotspeed, e.paused_rotaccel);
                }
                else if(e.data.kind == KindPositional && e.controller) {
                    auto &c = static_cast<Audio::PositionalController&>(*e.controller);
                    c.SetVelocity(e.paused_vel);
                    if(e.paused_hastarget)
                        c.Move(e.paused_target, e.paused_maxspeed, e.paused_accel);
                }

                if(e.controller && e.controller->HasData())
                    e.controller->Play();
            }
            
            simgov.SetTimeMultiplier(run_simspeed);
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
            float prev_simtime = simtime;
            float next_simtime = prev_simtime + dt * run_simspeed;
            simtime = next_simtime;
            
            for(auto &e : sc.entities) {
                float cur_t = prev_simtime;
                while(e.next < e.sorted.size() && e.sorted[e.next].time <= next_simtime) {
                    float act_t = e.sorted[e.next].time;
                    if(act_t > cur_t) {
                        e.shadow.Step((act_t - cur_t) / run_simspeed);
                        cur_t = act_t;
                    }
                    execute(e, e.sorted[e.next++]);
                }
                
                if(cur_t == prev_simtime) {
                    if(dt > 0.f)
                        e.shadow.Step(dt);
                }
                else if(next_simtime > cur_t) {
                    e.shadow.Step((next_simtime - cur_t) / run_simspeed);
                }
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
