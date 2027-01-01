#include "Gorgon/UI.h"
#include <Gorgon/Scene.h>
#include <Gorgon/Scene/SimpleScene.h>
#include <Gorgon/Scene/UIScene.h>
#include <Gorgon/Widgets/Button.h>
#include <Gorgon/Widgets/Textbox.h>
#include <Gorgon/Widgets/Window.h>

#define CATCH_CONFIG_MAIN

#include <catch2/catch_test_macros.hpp>

using namespace Gorgon;


enum Scenes : SceneID {
	SCENE_1,
	SCENE_2,
};

class Scene1 : public Gorgon::Scene {
public:
	Scene1(Gorgon::SceneManager &parent, SceneID id, int &mod) :
		Scene(parent, id),
		mod(mod)
	{
		mod = 0;
	}

	virtual bool RequiresKeyInput() const override {
		return true;
	}


	virtual void keyevent(Gorgon::Input::Key key, float status) override {
		
	}

protected:
	virtual void activate() override {
		mod += 4;
	}

	virtual void deactivate() override {
		mod += 8;

	}

	virtual void doframe(unsigned int delta) override {
		mod += 1;
	}


	virtual void render() override {
		mod += 2;
	}

	int &mod;
};

static void EnsureInitialized() {
	static bool initialized = false;
	if(!initialized) {
		Initialize("Unittestscene");
		UI::Initialize();
		initialized = true;
	}
}

TEST_CASE("All", "[Scene]") {

	EnsureInitialized();

	SceneManager manager({200, 200}, "Manager");

	int mods1 = 5, mods2;

	REQUIRE(manager.GetSceneCount() == 0);

	REQUIRE_FALSE(manager.SceneExists(SCENE_1));

	manager.NewScene<Scene1>(SCENE_1, mods1);

	REQUIRE(mods1 == 0);

	REQUIRE(manager.SceneExists(SCENE_1));
	REQUIRE_FALSE(manager.SceneExists(SCENE_2));

	REQUIRE(manager.GetSceneCount() == 1);

	manager.SwitchScene(SCENE_1);

	REQUIRE(mods1 == 4);

	mods1 = 0;

	manager.SwitchScene(NoSceneID);

	REQUIRE(mods1 == 8);

	mods1 = 0;

	manager.Step();

	REQUIRE(mods1 == 0);

	manager.SwitchScene(SCENE_1);

	mods1 = 0;

	manager.Step();

	REQUIRE(mods1 == 3);

	mods1 = 0;

	manager.NewScene<Scene1>(SCENE_2, mods2);

	REQUIRE(manager.GetSceneCount() == 2);

	manager.Step();

	REQUIRE(mods2 == 0);
	REQUIRE(mods1 == 3);

	mods1 = 0;

	manager.SwitchScene(SCENE_2);

	REQUIRE(mods2 == 4);
	REQUIRE(mods1 == 8);

	mods1 = 0;
	mods2 = 0;

	manager.Step();

	REQUIRE(mods2 == 3);
	REQUIRE(mods1 == 0);

	mods2 = 0;
}

TEST_CASE("SimpleScene and UIScene", "[Scene]") {
	EnsureInitialized();
	SceneManager manager({300, 240}, "Manager");

	class MySimple : public SimpleScene {
	public:
		using SimpleScene::SimpleScene;

		bool RequiresKeyInput() const override { return true; }

		void SetupMouse() {
			mouse.SetClick([this]() { mouseClicks++; });
		}

		int frames = 0;
		int renders = 0;
		int keys = 0;
		int mouseClicks = 0;

	protected:
		void doframe(unsigned int) override { frames++; }
		void render() override { renders++; }
		void keyevent(Input::Key, float) override { keys++; }
	};

	class MyUI : public UIScene {
	public:
		MyUI(SceneManager &mgr, SceneID id) : UIScene(mgr, id) {
			box.Resize(UI::Pixels(120, 30));
			ui.Add(box);
		}

		Widgets::Textbox box;

		UI::WidgetContainer::FocusStrategy ActiveUIStrategy() const {
			return ui.GetFocusStrategy();
		}

		void SetUIStrategy(UI::WidgetContainer::FocusStrategy s) {
			SetFocusStrategy(s);
		}
	};

	auto &simple = manager.NewScene<MySimple>(SCENE_1);
	simple.SetupMouse();
	auto &uiScene = manager.NewScene<MyUI>(SCENE_2);

	REQUIRE_FALSE(uiScene.RequiresKeyInput());
	REQUIRE(uiScene.ActiveUIStrategy() == UI::WidgetContainer::AllowAll);

	manager.SwitchScene(SCENE_1);
	manager.Step();
	REQUIRE(simple.frames == 1);
	REQUIRE(simple.renders == 1);
	REQUIRE(manager.GetFocusStrategy() == UI::WidgetContainer::Strict);

	REQUIRE(simple.DispatchKey(Input::Keyboard::Keycodes::A, 1.f));
	REQUIRE(simple.keys == 1);

	MouseHandler mh;
	manager.propagate_mouseevent(Input::Mouse::EventType::HitCheck, {50, 50}, Input::Mouse::Button::Left, 1.f, mh);
	REQUIRE(manager.propagate_mouseevent(Input::Mouse::EventType::Click, {50, 50}, Input::Mouse::Button::Left, 1.f, mh));
	REQUIRE(simple.mouseClicks == 1);

	manager.SwitchScene(SCENE_2);
	REQUIRE(manager.GetFocusStrategy() == UI::WidgetContainer::AllowAll);

	uiScene.SetUIStrategy(UI::WidgetContainer::SemiStrict);
	REQUIRE(manager.GetFocusStrategy() == UI::WidgetContainer::SemiStrict);

	REQUIRE(uiScene.box.Focus());
	REQUIRE(uiScene.DispatchChar('x'));
	REQUIRE(uiScene.box.GetText() == "x");
}

TEST_CASE("Scene mouse routing and focus strategies (#50)", "[Scene]") {
	EnsureInitialized();
	SceneManager manager({300, 240}, "Manager");

	class RoutingScene : public Scene {
	public:
		RoutingScene(SceneManager &mgr, SceneID id) : Scene(mgr, id) {
			uiMouse.Move(10, 10);
			uiMouse.Resize(80, 30);
			uiMouse.SetClick([this]() { uiClicks++; });
			ui.GetLayer().Add(uiMouse);

			mouse.SetClick([this]() { sceneClicks++; });
		}

		bool RequiresKeyInput() const override { return true; }

		void SetStrategy(UI::WidgetContainer::FocusStrategy s) {
			SetFocusStrategy(s);
		}

		Input::Layer uiMouse;
		int uiClicks = 0;
		int sceneClicks = 0;
		int keyCount = 0;

	protected:
		void doframe(unsigned int) override { }
		void render() override { }
		void keyevent(Input::Key, float) override { keyCount++; }
	};

	auto &sc = manager.NewScene<RoutingScene>(SCENE_1);
	manager.SwitchScene(SCENE_1);
	manager.Step();

	MouseHandler mh;
	// Clicking inside UI layer hits UI, not scene mouse layer
	manager.propagate_mouseevent(Input::Mouse::EventType::HitCheck, {30, 20}, Input::Mouse::Button::Left, 1.f, mh);
	REQUIRE(manager.propagate_mouseevent(Input::Mouse::EventType::Click, {30, 20}, Input::Mouse::Button::Left, 1.f, mh));
	REQUIRE(sc.uiClicks == 1);
	REQUIRE(sc.sceneClicks == 0);

	// Clicking outside UI widget falls through to scene mouse layer
	manager.propagate_mouseevent(Input::Mouse::EventType::HitCheck, {200, 180}, Input::Mouse::Button::Left, 1.f, mh);
	REQUIRE(manager.propagate_mouseevent(Input::Mouse::EventType::Click, {200, 180}, Input::Mouse::Button::Left, 1.f, mh));
	REQUIRE(sc.uiClicks == 1);
	REQUIRE(sc.sceneClicks == 1);

	// Strict blocks button focus inside Widgets::Window, SemiStrict allows it
	Widgets::Window win("Popup", false);
	Widgets::Button winBtn("OK");
	win.Add(winBtn);
	manager.WindowContainer().Add(win);

	REQUIRE(manager.GetFocusStrategy() == UI::WidgetContainer::Strict);
	REQUIRE_FALSE(winBtn.AllowFocus());

	sc.SetStrategy(UI::WidgetContainer::SemiStrict);
	REQUIRE(manager.GetFocusStrategy() == UI::WidgetContainer::SemiStrict);
	REQUIRE(winBtn.AllowFocus());
}

TEST_CASE("Multi-scene compositing and underlying scenes (#53)", "[Scene]") {
	EnsureInitialized();

	struct TestSceneManager : public SceneManager {
		using SceneManager::SceneManager;
		void TriggerResize() { resized(); }
	};

	TestSceneManager manager({300, 240}, "Manager");

	enum { BASE = 10, MID = 11, TOP = 12 };

	class TrackScene : public SimpleScene {
	public:
		using SimpleScene::SimpleScene;

		bool RequiresKeyInput() const override { return false; }

		void AddUnderlying(SceneID id, bool render = false, bool resize = true) {
			RegisterUnderlyingScene(id, render, resize);
		}

		void RemoveUnderlying(SceneID id) {
			UnregisterUnderlyingScene(id);
		}

		bool HasUnderlying(SceneID id) const {
			return HasUnderlyingScene(id);
		}

		void SetupMouse() {
			mouse.SetClick([this]() { mouseClicks++; });
		}

		Layer &MainLayer() { return main; }

		int frames = 0;
		int renders = 0;
		int resizes = 0;
		int mouseClicks = 0;

	protected:
		void doframe(unsigned int) override { frames++; }
		void render() override { renders++; }
		void resized(const Geometry::Size &) override { resizes++; }
	};

	auto &base = manager.NewScene<TrackScene>(BASE);
	base.SetupMouse();
	auto &mid = manager.NewScene<TrackScene>(MID);
	auto &top = manager.NewScene<TrackScene>(TOP);

	// Chained: TOP -> MID (render=true, resize=true) -> BASE (render=false, resize=true)
	mid.AddUnderlying(BASE, false, true);
	top.AddUnderlying(MID, true, true);

	REQUIRE(top.HasUnderlying(MID));
	REQUIRE_FALSE(top.HasUnderlying(BASE));

	manager.SwitchScene(TOP);

	// All 3 main layers should be attached to manager
	REQUIRE(base.MainLayer().HasParent());
	REQUIRE(mid.MainLayer().HasParent());
	REQUIRE(top.MainLayer().HasParent());

	// Step: TOP does frame+render; MID does render only; BASE is frozen (neither)
	manager.Step();
	REQUIRE(top.frames == 1);
	REQUIRE(top.renders == 1);
	REQUIRE(mid.frames == 0);
	REQUIRE(mid.renders == 1);
	REQUIRE(base.frames == 0);
	REQUIRE(base.renders == 0);

	// Mouse::Blocker prevents clicks from reaching BASE's mouse layer
	MouseHandler mh;
	manager.propagate_mouseevent(Input::Mouse::EventType::HitCheck, {100, 100}, Input::Mouse::Button::Left, 1.f, mh);
	REQUIRE(manager.propagate_mouseevent(Input::Mouse::EventType::Click, {100, 100}, Input::Mouse::Button::Left, 1.f, mh));
	REQUIRE(base.mouseClicks == 0);

	// Resize forwards to MID and BASE; BASE gets a single render since render==false
	manager.TriggerResize();
	REQUIRE(top.resizes == 1);
	REQUIRE(mid.resizes == 1);
	REQUIRE(base.resizes == 1);
	REQUIRE(base.renders == 1);

	// Deleting an underlying scene safely detaches it without dangling
	manager.DeleteScene(BASE);
	REQUIRE_FALSE(manager.SceneExists(BASE));
	manager.Step();
	REQUIRE(top.frames == 2);

	// Deactivating TOP detaches MID and TOP
	manager.Deactivate();
	REQUIRE_FALSE(mid.MainLayer().HasParent());
	REQUIRE_FALSE(top.MainLayer().HasParent());
}

TEST_CASE("Underlying scene cycle detection (#53)", "[Scene]") {
	EnsureInitialized();
	SceneManager manager({300, 240}, "Manager");

	class LoopScene : public SimpleScene {
	public:
		using SimpleScene::SimpleScene;
		using SceneBase::HasUnderlyingScene;
		bool RequiresKeyInput() const override { return false; }
		void AddUnderlying(SceneID id) { RegisterUnderlyingScene(id); }
	protected:
		void doframe(unsigned int) override { }
		void render() override { }
	};

	auto &a = manager.NewScene<LoopScene>(SCENE_1);
	auto &b = manager.NewScene<LoopScene>(SCENE_2);

#if !defined(NDEBUG) && defined(TEST)
	// Self-registration triggers ASSERT (AssertationException under TEST)
	REQUIRE_THROWS_AS(a.AddUnderlying(SCENE_1), Utils::AssertationException);

	// Indirect loop (SCENE_1 -> SCENE_2 -> SCENE_1) triggers ASSERT during activation
	a.AddUnderlying(SCENE_2);
	b.AddUnderlying(SCENE_1);
	REQUIRE_THROWS_AS(manager.SwitchScene(SCENE_1), Utils::AssertationException);
#else
	// In Release (NDEBUG), ASSERT is disabled and cycle guards safely ignore/break cycles
	a.AddUnderlying(SCENE_1);
	REQUIRE_FALSE(a.HasUnderlyingScene(SCENE_1));

	a.AddUnderlying(SCENE_2);
	b.AddUnderlying(SCENE_1);
	REQUIRE_NOTHROW(manager.SwitchScene(SCENE_1));
#endif
}

TEST_CASE("Shortcuts dispatch, scene switching, and UI priority", "[Scene]") {
	EnsureInitialized();
	SceneManager manager({300, 240}, "Manager");

	class ToggleScene : public Scene {
	public:
		ToggleScene(SceneManager &parent, SceneID id, SceneID target) :
			Scene(parent, id), target(target)
		{
			Shortcuts.Set(Input::Keyboard::Keycodes::Escape, [this]() {
				escCount++;
				this->parent->SwitchScene(this->target);
			});

			Shortcuts.Set(Input::Keyboard::Keycodes::Backspace, [this]() {
				backspaceShortcutCount++;
			});

			input.Resize({150, 30});
			ui.Add(input);
		}

		bool RequiresKeyInput() const override { return true; }
		void ClearFocus() { ui.RemoveFocus(); }

		Widgets::Textbox input;
		int escCount = 0;
		int backspaceShortcutCount = 0;
		int keyEventCount = 0;
		SceneID target;

	protected:
		void doframe(unsigned int) override { }
		void render() override { }
		void keyevent(Input::Key, float) override {
			keyEventCount++;
		}
	};

	auto &s1 = manager.NewScene<ToggleScene>(SCENE_1, SCENE_2);
	auto &s2 = manager.NewScene<ToggleScene>(SCENE_2, SCENE_1);

	Input::Keyboard::CurrentModifier = Input::Keyboard::Modifier::None;
	manager.SwitchScene(SCENE_1);

	// Pressing Escape switches SCENE_1 -> SCENE_2 exactly once (no infinite loop / double-firing)
	manager.KeyEvent(Input::Keyboard::Keycodes::Escape, 1.0f);
	REQUIRE(manager.GetActiveScene().GetID() == SCENE_2);
	REQUIRE(s1.escCount == 1);
	REQUIRE(s2.escCount == 0);
	REQUIRE(s1.keyEventCount == 0); // shortcut consumed the key before keyevent()

	// Pressing Escape again switches SCENE_2 -> SCENE_1 exactly once
	manager.KeyEvent(Input::Keyboard::Keycodes::Escape, 1.0f);
	REQUIRE(manager.GetActiveScene().GetID() == SCENE_1);
	REQUIRE(s1.escCount == 1);
	REQUIRE(s2.escCount == 1);
	REQUIRE(s2.keyEventCount == 0);

	// Focused UI widget (Textbox) consumes Backspace before scene Shortcuts sees it
	s1.input.Focus();
	REQUIRE(s1.input.IsFocused());
	manager.KeyEvent(Input::Keyboard::Keycodes::Backspace, 1.0f);
	REQUIRE(s1.backspaceShortcutCount == 0);
	REQUIRE(s1.keyEventCount == 0);

	// Unfocused: Backspace reaches scene Shortcuts and is consumed before keyevent()
	s1.ClearFocus();
	REQUIRE_FALSE(s1.input.IsFocused());
	manager.KeyEvent(Input::Keyboard::Keycodes::Backspace, 1.0f);
	REQUIRE(s1.backspaceShortcutCount == 1);
	REQUIRE(s1.keyEventCount == 0);

	// Unbound key reaches Scene::keyevent()
	manager.KeyEvent(Input::Keyboard::Keycodes::A, 1.0f);
	REQUIRE(s1.keyEventCount == 1);

	// Window-attached Shortcuts runs as the last KeyEvent handler
	Window win({200, 200}, "WinShortcutOrder");
	int earlyCount = 0;
	int shortcutCount = 0;
	bool blockKey = true;

	win.KeyEvent.Register([&](Input::Key k, float state) {
		if(k == Input::Keyboard::Keycodes::F1 && state > 0.0f) {
			earlyCount++;
			return blockKey;
		}
		return false;
	});

	Input::Shortcuts winShortcuts(win);
	winShortcuts.Set(Input::Keyboard::Keycodes::F1, [&]() {
		shortcutCount++;
	});

	win.KeyEvent(Input::Keyboard::Keycodes::F1, 1.0f);
	REQUIRE(earlyCount == 1);
	REQUIRE(shortcutCount == 0);

	blockKey = false;
	win.KeyEvent(Input::Keyboard::Keycodes::F1, 1.0f);
	REQUIRE(earlyCount == 2);
	REQUIRE(shortcutCount == 1);
}
