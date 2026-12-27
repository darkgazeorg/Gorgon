target_sources(Gorgon
    PUBLIC
    FILE_SET HEADERS
    BASE_DIRS "${PROJECT_SOURCE_DIR}/Source"
    FILES
		Collection.h
		GarbageCollection.h
		Grid.h
		Grid/Algorithms.h
		Grid/Grid.h
		Grid/Internal.h
		Grid/Iterator.h
		Grid/JSON.h
		Grid/Operators.h
		Grid/Selection.h
		Grid/Traits.h
		Grid/View.h
		Hashmap.h
		Image.h
		Iterator.h
		Vector.h
		Wave.h
)
