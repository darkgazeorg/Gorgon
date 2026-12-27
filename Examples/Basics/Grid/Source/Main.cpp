#include "Renderer.h"
#include "Scenario.h"

#include <Gorgon/EntryPoint.h>
#include <Gorgon/Graphics/Layer.h>
#include <Gorgon/Input/Layer.h>
#include <Gorgon/Input/Mouse.h>
#include <Gorgon/UI.h>
#include <Gorgon/UI/Dimension.h>
#include <Gorgon/UI/RadioControl.h>
#include <Gorgon/UI/Window.h>
#include <Gorgon/Widgets/Button.h>
#include <Gorgon/Widgets/Checkbox.h>
#include <Gorgon/Widgets/Label.h>
#include <Gorgon/Widgets/Layerbox.h>
#include <Gorgon/Widgets/Panel.h>
#include <Gorgon/Widgets/Registry.h>
#include <Gorgon/Widgets/Textarea.h>
#include <Gorgon/WindowManager.h>

#include <memory>
#include <string>
#include <vector>

namespace UI       = Gorgon::UI;
namespace Widgets  = Gorgon::Widgets;
namespace Graphics = Gorgon::Graphics;
namespace Input    = Gorgon::Input;

using namespace Gorgon::UI::literals;
using namespace GridExplorer;

int Main(const std::vector<std::string> &) {
    Gorgon::Initialize("GridExplorer");

    UI::Window window({1440, 900}, "Gorgon Grid Explorer", "Gorgon Grid Explorer", true);
    UI::Initialize(8);
    window.Maximize();

    // Build all 9 teaching scenarios
    std::vector<Scenario> scenarios;
    scenarios.push_back(CreateBasicsAndViewsScenario());
    scenarios.push_back(CreateSelectionsAndFilteringScenario());
    scenarios.push_back(CreateFloodAndRegionsScenario());
    scenarios.push_back(CreateDistanceAndCirclesScenario());
    scenarios.push_back(CreateVisibilityAndRayCastScenario());
    scenarios.push_back(CreatePathfindingAndMovementScenario());
    scenarios.push_back(CreateHexGridsScenario());
    scenarios.push_back(CreateOperatorsAndTransformsScenario());
    scenarios.push_back(CreateSerializationScenario());

    AppState state;
    GridRenderer renderer;

    int activeScenarioIdx = 0;
    int activeOpIdx = 0;
    bool showSettings = false;
    bool showTileDefs = false;

    // ---- Layout Widgets ----
    // Add canvas first so sibling panels and dropdown popups sit above it in z-order.
    Widgets::Layerbox canvas(Widgets::Registry::Layerbox_Regular);
    window.Add(canvas);

    Widgets::Panel leftPanel(Widgets::Registry::Panel_Left);
    leftPanel.EnableScroll(true, false);
    window.Add(leftPanel);

    Widgets::Panel topPanel(Widgets::Registry::Panel_Top);
    window.Add(topPanel);

    Widgets::Panel rightPanel(Widgets::Registry::Panel_Right);
    rightPanel.EnableScroll(true, false);
    window.Add(rightPanel);

    Widgets::Panel bottomPanel(Widgets::Registry::Panel_Bottom);
    window.Add(bottomPanel);

    Graphics::Layer gridLayer;
    canvas.GetLayer().Add(gridLayer);
    Input::Layer mouseLayer;
    canvas.GetLayer().Add(mouseLayer);

    // ---- Top strip (hint + live result status) ----
    Widgets::Label hintLabel("", Widgets::Registry::Label_Bold);
    topPanel.Add(hintLabel);

    Widgets::Label statusLabel("", Widgets::Registry::Label_Info);
    topPanel.AddUnder(statusLabel);

    // ---- Bottom code panel (toolbar + monospace Textarea_Code) ----
    Widgets::Label codeTitle("C++ Code Snippet", Widgets::Registry::Label_Bold);
    bottomPanel.Add(codeTitle);

    Widgets::Checkbox showDefsChk("Show Tile/Traits", Widgets::Registry::Checkbox_Button);
    bottomPanel.AddNextTo(showDefsChk);

    Widgets::Button copyBtn("Copy Code");
    bottomPanel.AddNextTo(copyBtn);

    Widgets::Label copyFeedback("");
    bottomPanel.AddNextTo(copyFeedback);

    Widgets::Button quitBtn("Quit");
    bottomPanel.AddNextTo(quitBtn);

    Widgets::Textarea codeArea(Widgets::Registry::Textarea_Code);
    codeArea.SetReadonly(true);
    codeArea.SetWordWrap(false);
    bottomPanel.AddUnder(codeArea);

    // ---- Left sidebar (Scenarios + Operations + Scenario Settings / Reset) ----
    Widgets::Label scenariosTitle("Scenarios", Widgets::Registry::Label_Bold);
    leftPanel.Add(scenariosTitle);

    UI::RadioControl<int> scenarioRadio;
    std::vector<std::unique_ptr<Widgets::Checkbox>> scenarioButtons;
    for(int i = 0; i < int(scenarios.size()); ++i) {
        auto btn = std::make_unique<Widgets::Checkbox>(Widgets::Registry::Checkbox_Button);
        btn->SetText(scenarios[i].title);
        btn->SetWidth(100_perc);
        leftPanel.AddUnder(*btn);
        scenarioRadio.Add(i, *btn);
        scenarioButtons.push_back(std::move(btn));
    }

    Widgets::Label opsTitle("Operations", Widgets::Registry::Label_Bold);
    leftPanel.AddUnder(opsTitle);

    Widgets::Panel opsPanel(Widgets::Registry::Panel_Blank);
    opsPanel.EnableScroll(true, false);
    opsPanel.SetHeight(UI::Pixels(210));
    leftPanel.AddUnder(opsPanel);

    Widgets::Checkbox settingsBtn("Scenario Settings", Widgets::Registry::Checkbox_Button);
    settingsBtn.SetWidth(100_perc);
    leftPanel.AddUnder(settingsBtn);

    Widgets::Button resetMapBtn("Reset Map");
    resetMapBtn.SetWidth(100_perc);
    leftPanel.AddUnder(resetMapBtn);

    // Dynamic hosts for operations list and right inspector
    DynamicPanelHost opsHost(opsPanel);
    DynamicPanelHost rightHost(rightPanel);
    std::unique_ptr<UI::RadioControl<int>> opRadio;

    // ---- Responsive Layout ----
    auto updateLayout = [&]() {
        const auto sz = window.GetInteriorSize();
        const int totalW = std::max(800, sz.Width);
        const int totalH = std::max(600, sz.Height);

        const int leftW   = 250;
        const int rightW  = 250;
        const int topH    = 62;
        const int bottomH = 200;
        const int midW    = std::max(200, totalW - leftW - rightW);
        const int midH    = std::max(200, totalH - topH - bottomH);

        leftPanel.Move(UI::Pixels(0, 0));
        leftPanel.Resize(UI::Pixels(leftW, totalH));

        topPanel.Move(UI::Pixels(leftW, 0));
        topPanel.Resize(UI::Pixels(midW + rightW, topH));
        hintLabel.Move(UI::Pixels(0, 0));
        hintLabel.SetWidth(UI::Pixels(midW + rightW - 24));
        statusLabel.Move(UI::Pixels(0, 26));
        statusLabel.SetWidth(UI::Pixels(midW + rightW - 24));

        canvas.Move(UI::Pixels(leftW, topH));
        canvas.Resize(UI::Pixels(midW, midH));
        canvas.Refresh();
        mouseLayer.Resize(canvas.GetLayer().GetSize());

        rightPanel.Move(UI::Pixels(leftW + midW, topH));
        rightPanel.Resize(UI::Pixels(rightW, midH));

        bottomPanel.Move(UI::Pixels(leftW, topH + midH));
        bottomPanel.Resize(UI::Pixels(midW + rightW, bottomH));

        int tx = 0;
        codeTitle.Move(UI::Pixels(tx, 0));
        codeTitle.SetWidth(UI::Pixels(260));
        tx += 268;
        showDefsChk.Move(UI::Pixels(tx, 0));
        showDefsChk.SetWidth(UI::Pixels(150));
        tx += 158;
        copyBtn.Move(UI::Pixels(tx, 0));
        copyBtn.SetWidth(UI::Pixels(110));
        tx += 118;
        copyFeedback.Move(UI::Pixels(tx, 0));
        copyFeedback.SetWidth(UI::Pixels(120));
        quitBtn.Move(UI::Pixels(std::max(tx + 128, midW + rightW - 104), 0));
        quitBtn.SetWidth(UI::Pixels(80));
        codeArea.Move(UI::Pixels(0, 36));
        codeArea.Resize(UI::Pixels(std::max(200, midW + rightW - 24), std::max(80, bottomH - 48)));

        // Size opsPanel inside leftPanel
        int innerLeftW = std::max(180, leftW - 24);
        opsPanel.SetWidth(UI::Pixels(innerLeftW));

        renderer.Render(gridLayer, state, canvas.GetCurrentSize());
    };

    // ---- Refresh UI & Render ----
    auto refreshCode = [&]() {
        if(showTileDefs) {
            codeTitle.SetText("Shared Tile & Traits");
            codeArea.SetText(SharedTileSetupCode());
            return;
        }
        auto &sc = scenarios[activeScenarioIdx];
        auto &op = sc.operations[activeOpIdx];
        codeTitle.SetText("C++ Snippet — " + op.name);
        if(!state.codeOverride.empty())
            codeArea.SetText(state.codeOverride);
        else if(op.getCode)
            codeArea.SetText(op.getCode(state));
        else
            codeArea.SetText("");
    };

    auto refreshStatus = [&]() {
        auto &op = scenarios[activeScenarioIdx].operations[activeOpIdx];
        hintLabel.SetText(op.hint);

        std::string hoverStr;
        if(state.map.IsInside(state.hover)) {
            const Tile &t = state.map(state.hover);
            hoverStr = "  |  Hover (" + std::to_string(state.hover.X) + "," +
                       std::to_string(state.hover.Y) + "): " + TileName(t.type) +
                       " (cost=" + FormatFloat(t.MoveCost()) + ")";
        }
        statusLabel.SetText(state.infoText + hoverStr);
    };

    std::function<void()> refreshView = [&]() {
        refreshStatus();
        refreshCode();
        renderer.Render(gridLayer, state, canvas.GetCurrentSize());
    };

    // ---- Rebuild Right Inspector Panel ----
    auto rebuildRightPanel = [&]() {
        rightHost.Clear();
        auto &sc = scenarios[activeScenarioIdx];
        auto &op = sc.operations[activeOpIdx];

        if(showSettings && sc.buildSettings) {
            auto &hdr = rightHost.Make<Widgets::Label>("Scenario Settings", Widgets::Registry::Label_Bold);
            hdr.SetWidth(100_perc);
            rightHost.panel.Add(hdr);
            sc.buildSettings(rightHost, state, [&]() {
                auto &curOp = scenarios[activeScenarioIdx].operations[activeOpIdx];
                if(curOp.onActivate) curOp.onActivate(state);
                refreshView();
            });
        }
        else {
            auto &hdr = rightHost.Make<Widgets::Label>(op.name, Widgets::Registry::Label_Bold);
            hdr.SetWidth(100_perc);
            rightHost.panel.Add(hdr);

            auto &desc = rightHost.Make<Widgets::Label>(sc.description, Widgets::Registry::Label_Info);
            desc.SetWidth(100_perc);
            rightHost.panel.AddUnder(desc);

            if(op.buildControls) {
                op.buildControls(rightHost, state, refreshView);
            }
            else if(sc.buildSettings) {
                // Conveniently expose shared settings when an operation has no bespoke buttons
                auto &sh = rightHost.Make<Widgets::Label>("Settings", Widgets::Registry::Label_Bold);
                sh.SetWidth(100_perc);
                rightHost.panel.AddUnder(sh);
                sc.buildSettings(rightHost, state, [&]() {
                    auto &curOp = scenarios[activeScenarioIdx].operations[activeOpIdx];
                    if(curOp.onActivate) curOp.onActivate(state);
                    refreshView();
                });
            }
        }
    };

    // ---- Select Operation ----
    auto selectOperation = [&](int opIdx) {
        auto &sc = scenarios[activeScenarioIdx];
        if(opIdx < 0 || opIdx >= int(sc.operations.size())) return;
        activeOpIdx = opIdx;
        showSettings = false;
        settingsBtn = false;
        state.codeOverride.clear();
        auto &op = sc.operations[activeOpIdx];
        if(op.onActivate) op.onActivate(state);
        rebuildRightPanel();
        refreshView();
    };

    // ---- Rebuild Operations List for Active Scenario ----
    auto selectScenario = [&](int scIdx, bool resetMap = true) {
        if(scIdx < 0 || scIdx >= int(scenarios.size())) return;
        activeScenarioIdx = scIdx;
        activeOpIdx = 0;
        showSettings = false;
        settingsBtn = false;
        state.codeOverride.clear();

        auto &sc = scenarios[activeScenarioIdx];
        if(resetMap && sc.setupMap) sc.setupMap(state);
        settingsBtn.SetEnabled(bool(sc.buildSettings));

        opsHost.Clear();
        opRadio = std::make_unique<UI::RadioControl<int>>();

        for(int i = 0; i < int(sc.operations.size()); ++i) {
            auto &btn = opsHost.Make<Widgets::Checkbox>(Widgets::Registry::Checkbox_Button);
            btn.SetText(sc.operations[i].name);
            btn.SetWidth(100_perc);
            if(i == 0) opsHost.panel.Add(btn);
            else       opsHost.panel.AddUnder(btn);
            opRadio->Add(i, btn);
        }
        *opRadio = 0;
        opRadio->ChangedEvent.Register([&](int idx) {
            selectOperation(idx);
        });

        updateLayout();
        selectOperation(0);
    };

    // ---- Wire Global Events ----
    scenarioRadio.ChangedEvent.Register([&](int idx) {
        selectScenario(idx, true);
    });

    settingsBtn.ChangedEvent.Register([&]() {
        showSettings = bool(settingsBtn);
        rebuildRightPanel();
    });

    resetMapBtn.ClickEvent.Register([&]() {
        auto &sc = scenarios[activeScenarioIdx];
        if(sc.setupMap) sc.setupMap(state);
        auto &op = sc.operations[activeOpIdx];
        if(op.onActivate) op.onActivate(state);
        refreshView();
    });

    showDefsChk.ChangedEvent.Register([&]() {
        showTileDefs = bool(showDefsChk);
        refreshCode();
    });

    copyBtn.ClickEvent.Register([&]() {
        Gorgon::WindowManager::SetClipboardText(codeArea.GetText());
        copyFeedback.SetText("Copied!");
    });

    quitBtn.ClickEvent.Register([&]() {
        window.Quit();
    });

    window.ClosingEvent.Register([&]() {
        window.Quit();
    });

    window.ResizedEvent.Register([&]() {
        updateLayout();
    });

    // ---- Mouse Interaction on Canvas ----
    mouseLayer.SetMove([&](Point p) {
        const auto csz = canvas.GetLayer().GetSize();
        if(p.X < 0 || p.Y < 0 || p.X >= csz.Width || p.Y >= csz.Height)
            return false;
        Point cell = renderer.PixelToCell(p, state, canvas.GetCurrentSize());
        if(cell == state.hover) return true;
        state.hover = cell;
        if(state.map.IsInside(cell)) {
            auto &op = scenarios[activeScenarioIdx].operations[activeOpIdx];
            if(op.onHover) {
                op.onHover(state, cell);
                refreshCode();
            }
        }
        refreshStatus();
        renderer.Render(gridLayer, state, canvas.GetCurrentSize());
        return true;
    });

    mouseLayer.SetUp([&](Point p, Input::Mouse::Button btn) {
        Point cell = renderer.PixelToCell(p, state, canvas.GetCurrentSize());
        if(!state.map.IsInside(cell)) return false;
        auto &op = scenarios[activeScenarioIdx].operations[activeOpIdx];
        if(op.onClick) {
            op.onClick(state, cell, btn);
            copyFeedback.SetText("");
            refreshView();
            return true;
        }
        return false;
    });

    // Initial selection
    scenarioRadio = 0;
    selectScenario(0, true);

    window.Run();
    return 0;
}
