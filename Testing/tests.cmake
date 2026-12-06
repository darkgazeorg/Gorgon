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
	Audio
	PositionalAudio
	PlayOnce
	PDParser
	RenderPaths
	Scene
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
	GarbageCollection
	Geometry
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

if(OPENRGB)
	list(APPEND ManualTests
		OpenRGB
		OpenRGB_CLI
		OpenRGB_Raw
	)
endif()
