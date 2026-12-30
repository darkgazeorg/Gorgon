target_sources(Gorgon
    PUBLIC
    FILE_SET HEADERS
    BASE_DIRS "${PROJECT_SOURCE_DIR}/Source"
    FILES
		../Graphics/Layer.h
		../Graphics/Shaders.h
        AssetManager.h
        Camera.h
        Scene.h
        InputManager.hpp
        Layer.h
        Object.h
        Components.h
        ECS.h
        Gridmap.h
        WorldLayer.h
)

target_sources(Gorgon
    PRIVATE
		Layer.cpp
		Camera.cpp
		Scene.cpp
    WorldLayer.cpp
)

add_subdirectory(Components)
add_subdirectory(ECS)
