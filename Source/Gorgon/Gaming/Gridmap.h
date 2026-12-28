#pragma once

#include<Gorgon/Containers/Grid.h>

namespace Gorgon::Gaming{
    template<class T>
    class Gridmap : Gorgon::Containers::Grid<T>{
        enum class GridType{
            RECTANGLE,
            HEXAGON,
            ISOMETRIC
        };
        void Render(){
            //TODO
        }
    };
};