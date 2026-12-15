#include <Gorgon/Widgets/ColorPicker.h>
#include <Gorgon/Widgets/Dropdown.h>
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
    Widgets::ColorPicker cp;
    Widgets::ColorPicker cp2;
    cp2.Alpha = true;
    Widgets::ColorPlane pl;

    app.wind.Add(w);
    app.wind.Add(cp);
    app.wind.Add(cp2);
    app.wind.Add(pl);
    
    w.List.Add("Hello");
    w.List.Add("World");

    w.Move(1, 1);
    cp.Move(80_perc, 2);
    cp2.Move(1, 3);
    pl.Move(1, 4);

    app.wind.Run();

    return 0;
}
