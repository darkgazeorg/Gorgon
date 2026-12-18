target_sources(Gorgon
    PUBLIC
    FILE_SET HEADERS
    BASE_DIRS "${PROJECT_SOURCE_DIR}/Source"
    FILES
        ../Scene.h
        SceneBase.h
        Scene.h
        SimpleScene.h
        UIScene.h
        SceneManager.h
)

target_sources(Gorgon
    PRIVATE
        SceneBase.cpp
        Scene.cpp
        UIScene.cpp
        SceneManager.cpp
)
