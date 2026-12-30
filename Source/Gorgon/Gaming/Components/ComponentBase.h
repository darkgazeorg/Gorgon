#pragma once
#include"../Object.h"
namespace Gorgon::Gaming::Component{
    class ComponentBase{
        public:
            ComponentBase(Gorgon::Gaming::Object obj): owner_(obj){}
            Gorgon::Gaming::Object owner() {
                return owner_;
            }

        private:
            Gorgon::Gaming::Object owner_;
    };

};