set(ManualTests
	AdvancedText
	Animation
	Clipboard
	CGI
	DnD
	Filesystem
	FreeType
	Gscript
	Generic
	Grid
	Audio
	PositionalAudio
	PlayOnce
	PDParser
	RenderPaths
	Scene
	Synth
	Window
	Font
	HTMLRenderer
	UI_Component
	UI_Generate
	UI_WidgetTest
)

set(UnitTests
	Enum
	Event
	Filesystem
	FLAC
	Gaming
	GamingECS
	GarbageCollection
	Geometry
	Grid
	Hashmap
	HTTP
	JSON
	KeyRepeater
	Layer
	Logging
	EncodingImage
	Property
	Scene
	ScopeGuard
	String
	URI
	IO
	LZMA
	Synth
	Shortcuts
)

if(AUDIO)
	list(APPEND UnitTests
		Audio
	)
endif()

if(${SCRIPTING})
	list(APPEND UnitTests
		Scripting
	)
endif()

if(RGB)
	list(APPEND ManualTests
		RGB
		RGB_CLI
	)
	if(OPENRGB)
		list(APPEND ManualTests
			OpenRGB_Raw
		)
	endif()
endif()
