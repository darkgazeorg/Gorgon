target_sources(Gorgon
    PUBLIC
    FILE_SET HEADERS
    BASE_DIRS "${PROJECT_SOURCE_DIR}/Source"
    FILES
		../Audio.h
		Basic.h
		Controllers.h
        PositionalControllers.h
		Environment.h
        Listener.h
        Source.h
        Synth.h
)

target_sources(Gorgon
    PRIVATE
		Audio.cpp
		Controllers.cpp
		Environment.cpp
        Synth.cpp
		Listener.cpp
)

if(AUDIOLIB STREQUAL "PULSE")
    target_sources(Gorgon
        PRIVATE
            PulseAudio.inc.h
            PulseAudio.cpp
    )
endif()

if(AUDIOLIB STREQUAL "WASAPI")
    target_sources(Gorgon
        PRIVATE
            WASAPI.cpp
            WASAPI.inc.h
    )
endif()
