#pragma once
#include"Entity.h"
#include<iostream>
namespace Gorgon::Gaming::ECS{

    /// Type independent interface of the component pools.
    class BasePool{
        public:
        virtual ~BasePool()=default;
        /// Removes the component of the entity.
        virtual void Remove(const Entity& e){}
        /// Returns the number of components.
        virtual size_t size() const{ return 0;}
    };
};