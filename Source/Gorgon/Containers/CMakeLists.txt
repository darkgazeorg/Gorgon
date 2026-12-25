target_sources(Gorgon
    PUBLIC
    FILE_SET HEADERS
    BASE_DIRS "${PROJECT_SOURCE_DIR}/Source"
    FILES
		Collection.h
		GarbageCollection.h
		Grid.h
		Grid/Grid.h
		Grid/GridAlgorithms.h
		Grid/GridInternal.h
		Grid/GridIterator.h
		Grid/GridOperators.h
		Grid/GridSelection.h
		Grid/GridTraits.h
		Grid/GridView.h
		Hashmap.h
		Image.h
		Iterator.h
		Vector.h
		Wave.h
)
