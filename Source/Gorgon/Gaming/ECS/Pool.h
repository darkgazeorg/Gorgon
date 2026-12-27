#pragma once
#include"BasePool.h"
#include<vector>
#include<stdexcept>



namespace Gorgon::Gaming::ECS{

    /// @brief Pool for Data Components
    /// @tparam T is a custom data holder class 
    template<class T>
    class Pool: public BasePool{
        public:
            /// @brief has 1 to 1 relation with ownerIds
            std::vector<T> dense; 
            /// @brief has 1 to 1 relation with dense
            std::vector<uint32_t> ownerIds;
            /// @brief maps entity id to id inside of dense/ownerId pair , otherwise UINT32_MAX
            std::vector<uint32_t> sparse; 


            /// Adds a copy of the component, throws if the entity already has one.
            void Add(const Entity& e,const T& data){
                if(Has(e)) throw std::runtime_error("Entity already has added component!");
                dense.push_back(data);
                ownerIds.push_back(e.id);
                if(sparse.size()<=e.id){
                    sparse.resize(e.id+1,UINT32_MAX);
                }
                sparse[ownerIds.back()]=dense.size()-1;
            }
            /// Adds the component by moving, throws if the entity already has one.
            void Add(const Entity& e,T&& data){
                if(Has(e)) throw std::runtime_error("Entity already has added component!");
                dense.push_back(std::forward<T>(data));
                ownerIds.push_back(e.id);
                if(sparse.size()<=e.id){
                    sparse.resize(e.id+1,UINT32_MAX);
                }
                sparse[ownerIds.back()]=dense.size()-1;
            }
            /// Removes the component. The last component is moved to its place.
            void Remove(const Entity& e) override{
                if (!Has(e)) return;
                uint32_t idx     = sparse[e.id];
                uint32_t lastIdx = static_cast<uint32_t>(dense.size() - 1);

                if (idx != lastIdx) {
                    uint32_t movedId = ownerIds[lastIdx];
                    dense[idx]       = std::move(dense[lastIdx]);
                    ownerIds[idx]    = movedId;
                    sparse[movedId]  = idx;            
                }
                dense.pop_back();
                ownerIds.pop_back();
                sparse[e.id] = UINT32_MAX;
            }
            /// Returns the component or nullptr. Adding or removing components invalidates the pointer.
            T* Get(const Entity& e){
                if(!Has(e)) return nullptr;
                size_t pairId=sparse[e.id]; 
                return &dense[pairId];                    
            }
            /// Returns whether the entity has a component in this pool.
            bool Has(const Entity& e){
                if(e.id>=sparse.size()){return false;}
                uint32_t pairId=sparse[e.id];
                if(dense.size()<=pairId || ownerIds.size()<=pairId){return false;}
                if(sparse[e.id]==UINT32_MAX) return false;
                if(ownerIds[pairId] == e.id)return true;
                return false;
            }
            /// Returns the number of components.
            size_t size() const override{return dense.size();}

    };
};