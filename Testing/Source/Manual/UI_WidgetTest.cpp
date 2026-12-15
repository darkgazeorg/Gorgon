#include "Gorgon/Widgets/Dropdown.h"
#include "GraphicsHelper.h"

#include <Gorgon/Widgets/Generator.h>
#include <Gorgon/UI/Window.h>
#include <Gorgon/UI/Organizers/Flow.h>
#include <Gorgon/Widgets/Window.h>
#include <Gorgon/Widgets/TabPanel.h>
#include <Gorgon/Widgets/Button.h>
#include <Gorgon/UI/Dialog.h>
#include <Gorgon/Widgets/Label.h>
#include <string>

std::string helptext =
    "Key list:\n"
    "esc\tClose\n"
    ;

using namespace Gorgon;
using namespace Gorgon::UI::literals;

int main() {
    basic_Application<UI::Window> app("uitest", "UI Widget Test", helptext, 1, 0x80);

    //auto &org = app.wind.CreateOrganizer<UI::Organizers::Flow>();
    Widgets::DropdownList<std::string> w;

    app.wind.Add(w);
    w.Location.X = 50_perc;
    
    w.List.Add("Hello");
    w.List.Add("World");
    w.Move(1, 1);

    app.wind.Run();

    return 0;
}
