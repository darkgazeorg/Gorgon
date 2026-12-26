
# Remove stale in-source generated shader files so the compiler always picks up
# the ones generated in CMAKE_CURRENT_BINARY_DIR for the active backend.
file(REMOVE
    "${CMAKE_CURRENT_SOURCE_DIR}/ShaderSrc.strings.gen"
    "${CMAKE_CURRENT_SOURCE_DIR}/MaskedShaderSrc.strings.gen"
)

if(GORGON_GL_VULKAN)
    target_embed_spirv(Gorgon ShaderSrc.strings.gen
        "Shaders/Vulkan/Simple_V.glsl"
        "Shaders/Vulkan/NoTex_V.glsl"
        "Shaders/Vulkan/Simple_F.glsl"
        "Shaders/Vulkan/Alpha_F.glsl"
        "Shaders/Vulkan/Fill_F.glsl"
        "Shaders/Vulkan/ToMask_F.glsl"
        "Shaders/Vulkan/ToMaskFill_F.glsl"
    )

    target_embed_spirv(Gorgon MaskedShaderSrc.strings.gen
        "Shaders/Vulkan/Masked_V.glsl"
        "Shaders/Vulkan/MaskedAlpha_F.glsl"
        "Shaders/Vulkan/MaskedNoTex_V.glsl"
        "Shaders/Vulkan/MaskedFill_F.glsl"
        "Shaders/Vulkan/Masked_F.glsl"
    )
else()
    target_embed_shaders(Gorgon ShaderSrc.strings.gen
    	"Shaders/Simple_V.glsl"
    	"Shaders/NoTex_V.glsl"	
    	"Shaders/Simple_F.glsl"	
    	"Shaders/Alpha_F.glsl"	
    	"Shaders/Fill_F.glsl"	
    	"Shaders/ToMask_F.glsl"	
    	"Shaders/ToMaskFill_F.glsl"	
    )

    target_embed_shaders(Gorgon MaskedShaderSrc.strings.gen
    	"Shaders/Masked_V.glsl"
    	"Shaders/MaskedAlpha_F.glsl"	
    	"Shaders/MaskedNoTex_V.glsl"	
    	"Shaders/MaskedFill_F.glsl"
    	"Shaders/Masked_F.glsl"
    )
endif()


target_sources(Gorgon
    PUBLIC
    FILE_SET HEADERS
    BASE_DIRS "${PROJECT_SOURCE_DIR}/Source"
    FILES
		../Graphics.h
		AdvancedPrinter.h
		AdvancedPrinterImpl.h
		AdvancedPrinterConstants.h
		Animations.h
		Bitmap.h
		BitmapFont.h
		BlankImage.h
		Color.h
		ColorSpaces.h
		Drawables.h
		EmptyImage.h
		Font.h
		Layer.h
		Line.h
		MaskedObject.h
		Pointer.h
		Rectangle.h
		ScalableObject.h
		StackedObject.h
		Shaders.h
		Texture.h
		TextureAnimation.h
		TextureSource.h
		TextureTargets.h
		TintedObject.h
)

target_sources(Gorgon
    PRIVATE
		AdvancedPrinter.cpp
		Bitmap.cpp
		Color.cpp
		ColorSpaces.cpp
		Font.cpp
		BitmapFont.cpp
		Graphics.cpp
		Layer.cpp
		Line.cpp
		Pointer.cpp
		Rectangle.cpp
		Shaders.cpp
)

if(FreeType)
    target_sources(Gorgon
        PUBLIC
        FILE_SET HEADERS
        BASE_DIRS "${PROJECT_SOURCE_DIR}/Source"
        FILES
            FreeType.h
    )
    target_sources(Gorgon
        PRIVATE
            FreeType.cpp
    )
endif()
