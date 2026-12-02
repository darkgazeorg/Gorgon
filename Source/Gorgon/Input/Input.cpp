#include "../Input.h"
#include "Keyboard.h"

namespace Gorgon :: Input {
	
	namespace Keyboard {
		Modifier CurrentModifier=Modifier::None;

		Event<> LayoutChangedEvent;
	}
	
    bool AllowCharEvent = false;
}
