target_sources(Gorgon
    PUBLIC
    FILE_SET HEADERS
    BASE_DIRS "${PROJECT_SOURCE_DIR}/Source"
    FILES
        Entity.h
        EntityAllocator.h
        BasePool.h
        Pool.h
        Script.h
        ScriptPool.h
        World.h
)

target_sources(Gorgon
    PRIVATE
        EntityAllocator.cpp
        ScriptPool.cpp
        World.cpp
)
