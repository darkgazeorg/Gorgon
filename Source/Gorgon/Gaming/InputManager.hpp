#pragma once

#include<unordered_map>
#include<Gorgon/Input.h>

namespace Gorgon::Gaming{

    /// @brief a class that manages input events inside of the Gaming Layer
    class InputManager{
        private:
        
        /// Keys that are currently held down.
        std::unordered_map<Gorgon::Input::Key,bool> inputMap;
        /// Keys that are pressed in this frame.
        std::unordered_map<Gorgon::Input::Key,bool> inputMapPressed;
        /// Keys that are released in this frame.
        std::unordered_map<Gorgon::Input::Key,bool> inputMapReleased;
        
        public:
        /// @brief Called on Scene's Key Event function
        /// @param key an arbitrary key that is pressed at that moment 
        /// @param pressed pressed or not pressed state of any key
        void DetectKeys(Gorgon::Input::Key key,float pressed){
            if(pressed){
                inputMap[key]=true;
                inputMapPressed[key]=true;
            }else{
                inputMap[key]=false;
                inputMapReleased[key]=true;
            }
        }
        /// @brief Clear input maps that detects events one-time(pressed - released)
        void Clear(){
            inputMapPressed.clear();
            inputMapReleased.clear();
        }
        /// @brief  continuous event that handles key input down
        bool isKeyDown(Gorgon::Input::Key key){return inputMap[key];}
        /// @brief  continuous event that handles key input up
        bool isKeyUp(Gorgon::Input::Key key){return !inputMap[key];}
        /// @brief  one-time event that handles key input down 
        bool isKeyPressed(Gorgon::Input::Key key){return inputMapPressed[key];}
        /// @brief  one-time event that handles key input up 
        bool isKeyReleased(Gorgon::Input::Key key){return inputMapReleased[key];}
    };
};