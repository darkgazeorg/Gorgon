#pragma once

#include "SceneBase.h"

#include "../Event.h"
#include "../Main.h"
#include "../Containers/Hashmap.h"
#include "../UI/Window.h"
#include "../Time.h"



namespace Gorgon {

    /**
    * This class is a Window that manages scenes, allowing swapping,
    * handling input and game loop. This runner is most suitable for
    * games where there would be multiple scenes (intro, how to play,
    * game, pause screen, etc...) that compete with each other for
    * input and rendering.
    */
    class SceneManager : public UI::Window {
    public:
        using Window::Window;

        SceneManager() : Window() {
        }
        
        SceneManager(SceneManager &&) = default;
        
        SceneManager &operator =(SceneManager &&) = default;

        ~SceneManager() {
            scenes.Destroy();
        }

        /// Switches the current scene to the scene with the given id.
        /// Will throw std::runtime_error if scene is not found. If
        /// given id is NoSceneID, all scenes will be deactivated.
        void SwitchScene(SceneID scene);

        /// Deactivates all scenes
        void Deactivate();

        
        /// Moves keyboard input event to the top if there is a layer
        /// that accepts keyboard input.
        void ActivateKeyboard();

        /// Runs the application by running the active scene, 
        /// progressing OS events and rendering mechanism. This
        /// function will run until Quit is called.
        void Run() override;

        /// Steps the application by running the active scene, 
        /// progressing OS events and rendering mechanism.
        void Step() override {
            if(active) {
                active->doframe(Time::DeltaTime());
                active->render();
            }

            Gorgon::NextFrame();
        }

        /// Returns the number of scenes registered
        int GetSceneCount() const {
            return scenes.GetCount();
        }

        /// Returns if the given scene exists
        bool SceneExists(SceneID id) const {
            return scenes.Exists(id);
        }

        /// Returns the requested scene. If it does not exist, this
        /// function will throw runtime error.
        SceneBase &GetScene(SceneID scene) {
            return scenes[scene];
        }

        /// Returns if there is an active scene.
        bool HasActiveScene() const {
            return active != nullptr;
        }

        /// Returns the active scene. If there is no active scene, 
        /// this function throws runtime error.
        SceneBase &GetActiveScene() {
            if(!active) throw std::runtime_error("No active scene");
            return *active;
        }

        /// Deletes the given scene, nothing is done if the scene is
        /// not found
        void DeleteScene(SceneID scene) {
            scenes.Delete(scene);
        }

        /// Releases the ownership of the scene with the given ID,
        /// removing it from the manager. Using scene while it does
        /// not have parent might cause problems.
        SceneBase &Release(SceneID id);

        /// Assumes the ownership of the the given scene, adding it
        /// to the list of scenes.
        void Assume(SceneBase &scene) {
            scene.parent = this;
            scenes.Add(scene.id, scene);
        }

        /// Returns iterator to the first scene.
        auto begin() {
            return scenes.begin();
        }

        /// Returns iterator to the first scene.
        auto begin() const {
            return scenes.begin();
        }

        /// Returns iterator to the end of scenes.
        auto end()  {
            return scenes.end();
        }

        /// Returns iterator to the end of scenes.
        auto end() const {
            return scenes.end();
        }

        
        //TODO overload resize to resize panels of all scenes

        /// Creates a new scene using the given type and parameters.
        /// Scene class should always take parent layer first, then
        /// id and then the other parameters if they exists. When
        /// using this function, only specify the class as template
        /// parameter, the others will be resolved. If a scene with 
        /// the same id exists, it will be deleted. It is advisable
        /// to add new scenes at the start without activating any
        /// scene.
        ///
        /// @code
        /// enum SceneIDs {
        ///		SCENE_MENU,
        ///		SCENE_GAME
        /// };
        /// 
        /// //...
        ///
        /// class GameScene : public Scene {
        /// public:
        ///		GameScene(Gorgon::SceneManager &parent, SceneID id, int players);
        ///
        /// //...
        /// };
        /// 
        /// //...
        ///
        /// //Create the game scene with a single player.
        /// manager.NewScene<GameScene>(SCENE_GAME, 1);
        /// 
        /// manager.SwitchScene(SCENE_GAME);
        ///
        /// @endcode
        template<class S_, class ... P_>
        S_ &NewScene(SceneID id, P_ && ... params) {
            auto *s = new S_(*this, id, std::forward<P_>(params)...);

            scenes.Add(id, s, true);

            return *s;
        }

        /// This event will be fired whenever a scene is activated.
        Gorgon::Event<SceneManager, SceneBase&> ActivatedEvent{*this};

    protected:
        EventToken init();

        virtual void resized() override { if(active) active->resized(GetInteriorSize());  }

        Gorgon::Containers::Hashmap<SceneID, SceneBase> scenes;
        SceneBase *active = nullptr;
        EventToken inputtoken = init(); //to initialize token after window got constructed
    };

}
