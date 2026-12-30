target_sources(Gorgon
    PUBLIC
    FILE_SET HEADERS
    BASE_DIRS "${PROJECT_SOURCE_DIR}/Source"
    FILES
        AnimationPlayer.h
        Camera2D.h
        Transform.h
        ComponentBase.h
        RectangleDrawer.h
)
