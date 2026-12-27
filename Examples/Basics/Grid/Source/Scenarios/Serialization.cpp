#include "Scenario.h"

#include <Gorgon/Filesystem.h>
#include <Gorgon/Graphics/Bitmap.h>
#include <Gorgon/OS.h>
#include <Gorgon/Resource/File.h>
#include <Gorgon/Resource/Grid.h>
#include <Gorgon/Resource/GridJSON.h>
#include <Gorgon/Widgets/Button.h>
#include <Gorgon/Widgets/Label.h>

#include <fstream>
#include <sstream>

namespace GridExplorer {

    namespace {
        std::string GetExampleDir() {
            return Gorgon::Filesystem::Join(
                Gorgon::OS::User::GetDataPath(),
                "Gorgon",
                "GridExplorer"
            );
        }

        const char *StorageFormatName(Gorgon::Resource::Grid::StorageFormat fmt) {
            using F = Gorgon::Resource::Grid::StorageFormat;
            switch(fmt) {
                case F::Bool:      return "Bool (1 B)";
                case F::UInt8:     return "UInt8 (1 B)";
                case F::Int8:      return "Int8 (1 B)";
                case F::UInt16:    return "UInt16 (2 B)";
                case F::Int16:     return "Int16 (2 B)";
                case F::UInt32:    return "UInt32 (4 B)";
                case F::Int32:     return "Int32 (4 B)";
                case F::UInt64:    return "UInt64 (8 B)";
                case F::Int64:     return "Int64 (8 B)";
                case F::Float32:   return "Float32 (4 B)";
                case F::Float64:   return "Float64 (8 B)";
                case F::VectorInt: return "VectorInt";
                case F::Custom:    return "Custom";
            }
            return "Unknown";
        }

        void SetupSerMap(AppState &s) {
            s.isHexMode = false;
            s.showOrigin = false;
            s.showTarget = false;
            BuildDungeonMap(s.map);
        }
    }

    Scenario CreateSerializationScenario() {
        Scenario sc;
        sc.title = "9. JSON & Binary Resource";
        sc.description = "Opt-in Containers/Grid/JSON.h, binary Resource::Grid with auto-narrowing + LZMA, and GridJSON bridge.";
        sc.setupMap = SetupSerMap;

        // 1) JSON Preview
        {
            Operation op;
            op.name = "ToJSON Preview";
            op.hint = "Click cells to modify the map; JSON output updates live below.";
            auto updatePreview = [](AppState &s) {
                // Preview a compact 8x6 slice so the JSON stays easy to read
                auto sub = s.map.Slice(0, 0, 8, 6);
                Gorgon::Encoding::JSON json;
                auto val = Containers::ToJSON(sub);
                s.codeOverride = "// Containers::ToJSON(map.Slice(0, 0, 8, 6))\n" + json.Encode(val, 2);
                s.infoText = "Showing JSON for top-left 8x6 slice (opt-in Containers/Grid/JSON.h).";
            };
            op.onActivate = [updatePreview](AppState &s) {
                s.ResetOverlays();
                s.showSliceBox = true;
                s.slicePos = {0, 0};
                s.sliceSize = {8, 6};
                updatePreview(s);
            };
            op.onClick = [updatePreview](AppState &s, Point p, Input::Mouse::Button) {
                if(s.map.IsInside(p)) {
                    int next = (int(s.map(p).type) + 1) % 5;
                    s.map(p) = Tile::Type(next);
                    updatePreview(s);
                }
            };
            op.getCode = [](const AppState &) {
                return
                    "// Opt-in header (not included by Containers/Grid.h)\n"
                    "#include <Gorgon/Containers/Grid/JSON.h>\n"
                    "auto val = Containers::ToJSON(map); // {\"Width\": w, \"Height\": h, \"Data\": [...]}\n"
                    "Containers::SaveJSON(map, \"map.json\", 2); // pretty-printed with indent=2\n"
                    "Containers::LoadJSON(map, \"map.json\");";
            };
            sc.operations.push_back(std::move(op));
        }

        // 2) Save / Load JSON
        {
            Operation op;
            op.name = "Save & Load JSON";
            op.hint = "Saves/loads map.json in the user data folder and reports file size.";
            op.onActivate = [](AppState &s) {
                s.ResetOverlays();
                s.infoText = "Folder: " + GetExampleDir();
            };
            op.buildControls = [](DynamicPanelHost &h, AppState &s, std::function<void()> refresh) {
                auto &save = h.Make<Widgets::Button>("SaveJSON()");
                save.SetWidth(100_perc);
                save.ClickEvent.Register([&s, refresh]() {
                    try {
                        std::string dir = GetExampleDir();
                        Gorgon::Filesystem::CreateDirectory(dir);
                        std::string path = Gorgon::Filesystem::Join(dir, "example_map.json");
                        Containers::SaveJSON(s.map, path, 2);
                        s.infoText = "Saved JSON (" + std::to_string(Gorgon::Filesystem::Size(path)) + " bytes).";
                    }
                    catch(const std::exception &ex) {
                        s.infoText = std::string("Save error: ") + ex.what();
                    }
                    refresh();
                });
                h.panel.AddUnder(save);

                auto &load = h.Make<Widgets::Button>("LoadJSON()");
                load.SetWidth(100_perc);
                load.ClickEvent.Register([&s, refresh]() {
                    try {
                        std::string path = Gorgon::Filesystem::Join(GetExampleDir(), "example_map.json");
                        Containers::LoadJSON(s.map, path);
                        s.infoText = "Loaded JSON (" + std::to_string(s.map.GetWidth()) + "x" +
                                     std::to_string(s.map.GetHeight()) + ").";
                    }
                    catch(const std::exception &ex) {
                        s.infoText = std::string("Load error: ") + ex.what();
                    }
                    refresh();
                });
                h.panel.AddUnder(load);
            };
            op.getCode = [](const AppState &) {
                return
                    "// Uses Traits::ToJSON/FromJSON, Tile::ToJSON/FromJSON, reflection, or Encoding\n"
                    "#include <Gorgon/Containers/Grid/JSON.h>\n"
                    "Containers::SaveJSON(map, path, 2);\n"
                    "Containers::LoadJSON(map, path);";
            };
            sc.operations.push_back(std::move(op));
        }

        // 3) Resource::Grid binary (.gor)
        {
            Operation op;
            op.name = "Resource::Grid (.gor)";
            op.hint = "Packs Tile::Type into Resource::Grid with automatic integer narrowing + LZMA.";
            op.onActivate = [](AppState &s) {
                s.ResetOverlays();
                Gorgon::Resource::Grid res;
                res.FromGrid(s.map, [](const Tile &t) { return t.type; });
                size_t naiveBytes = size_t(s.map.GetTotalSize()) * sizeof(Tile);
                size_t packedBytes = res.GetRawData().size();
                s.infoText = "Format: " + std::string(StorageFormatName(res.GetStorageFormat())) +
                             "  |  Naive: " + std::to_string(naiveBytes) + " B -> Packed: " +
                             std::to_string(packedBytes) + " B (before LZMA)";
            };
            op.buildControls = [](DynamicPanelHost &h, AppState &s, std::function<void()> refresh) {
                auto &save = h.Make<Widgets::Button>("Save .gor (LZMA)");
                save.SetWidth(100_perc);
                save.ClickEvent.Register([&s, refresh]() {
                    try {
                        std::string dir = GetExampleDir();
                        Gorgon::Filesystem::CreateDirectory(dir);
                        std::string path = Gorgon::Filesystem::Join(dir, "example_map.gor");
                        Gorgon::Resource::File file;
                        auto &res = file.Root().CreateNew<Gorgon::Resource::Grid>();
                        res.FromGrid(s.map, [](const Tile &t) { return t.type; });
                        file.Save(path);
                        s.infoText = "Saved .gor (" + std::to_string(Gorgon::Filesystem::Size(path)) +
                                     " B, format=" + StorageFormatName(res.GetStorageFormat()) + ").";
                    }
                    catch(const std::exception &ex) {
                        s.infoText = std::string("Save error: ") + ex.what();
                    }
                    refresh();
                });
                h.panel.AddUnder(save);

                auto &load = h.Make<Widgets::Button>("Load .gor");
                load.SetWidth(100_perc);
                load.ClickEvent.Register([&s, refresh]() {
                    try {
                        std::string path = Gorgon::Filesystem::Join(GetExampleDir(), "example_map.gor");
                        Gorgon::Resource::File file;
                        file.LoadFile(path);
                        auto &res = file.Root().Get<Gorgon::Resource::Grid>(0);
                        s.map.Assign(res.ToGrid<Tile::Type>());
                        s.infoText = "Loaded .gor (" + std::to_string(s.map.GetWidth()) + "x" +
                                     std::to_string(s.map.GetHeight()) + ").";
                    }
                    catch(const std::exception &ex) {
                        s.infoText = std::string("Load error: ") + ex.what();
                    }
                    refresh();
                });
                h.panel.AddUnder(load);
            };
            op.getCode = [](const AppState &) {
                return
                    "// Type-erased binary resource with auto-narrowing (e.g. enum -> UInt8) + LZMA\n"
                    "Resource::File file;\n"
                    "auto &res = file.Root().CreateNew<Resource::Grid>();\n"
                    "// Projection lambda extracts tile IDs with zero temporary Grid copy\n"
                    "res.FromGrid(map, [](const Tile &t) { return t.type; });\n"
                    "file.Save(\"map.gor\");";
            };
            sc.operations.push_back(std::move(op));
        }

        // 4) JSON <-> Resource Bridge
        {
            Operation op;
            op.name = "JSON <-> Resource";
            op.hint = "Opt-in Resource/GridJSON.h converts between JSON files and Resource::Grid.";
            op.onActivate = [](AppState &s) {
                s.ResetOverlays();
                s.infoText = "Click 'Convert JSON -> .gor' to bridge formats via Resource/GridJSON.h.";
            };
            op.buildControls = [](DynamicPanelHost &h, AppState &s, std::function<void()> refresh) {
                auto &btn = h.Make<Widgets::Button>("Convert JSON -> .gor");
                btn.SetWidth(100_perc);
                btn.ClickEvent.Register([&s, refresh]() {
                    try {
                        std::string dir = GetExampleDir();
                        Gorgon::Filesystem::CreateDirectory(dir);
                        std::string jsonPath = Gorgon::Filesystem::Join(dir, "example_map.json");
                        std::string gorPath  = Gorgon::Filesystem::Join(dir, "bridged_map.gor");
                        Containers::SaveJSON(s.map, jsonPath, 2);

                        Gorgon::Resource::File file;
                        auto &res = file.Root().CreateNew<Gorgon::Resource::Grid>();
                        Gorgon::Resource::ImportJSON<Tile::Type>(res, jsonPath);
                        file.Save(gorPath);

                        s.infoText = "JSON " + std::to_string(Gorgon::Filesystem::Size(jsonPath)) +
                                     " B  ->  .gor " + std::to_string(Gorgon::Filesystem::Size(gorPath)) + " B";
                    }
                    catch(const std::exception &ex) {
                        s.infoText = std::string("Bridge error: ") + ex.what();
                    }
                    refresh();
                });
                h.panel.AddUnder(btn);
            };
            op.getCode = [](const AppState &) {
                return
                    "// Opt-in bridge converting JSON map files <-> Resource::Grid binary assets\n"
                    "#include <Gorgon/Resource/GridJSON.h>\n"
                    "Resource::ImportJSON<Tile::Type>(res, \"map.json\");      // JSON -> binary\n"
                    "Resource::ExportJSON<Tile::Type>(res, \"map_out.json\", 2); // binary -> JSON";
            };
            sc.operations.push_back(std::move(op));
        }

        // 5) Export Bitmap (PNG) via GetRGBAView + CopyFrom
        {
            Operation op;
            op.name = "Export Bitmap (PNG)";
            op.hint = "Converts map tiles directly into a Graphics::Bitmap via GetRGBAView().CopyFrom().";
            op.onActivate = [](AppState &s) {
                s.ResetOverlays();
                s.infoText = "Click 'Export map.png (RGBAView)' to write a pixel-per-tile PNG image.";
            };
            op.buildControls = [](DynamicPanelHost &h, AppState &s, std::function<void()> refresh) {
                auto &btn = h.Make<Widgets::Button>("Export map.png (RGBAView)");
                btn.SetWidth(100_perc);
                btn.ClickEvent.Register([&s, refresh]() {
                    try {
                        std::string dir = GetExampleDir();
                        Gorgon::Filesystem::CreateDirectory(dir);
                        std::string path = Gorgon::Filesystem::Join(dir, "example_map.png");

                        Graphics::Bitmap bmp(s.map.GetSize(), Graphics::ColorMode::RGBA);
                        bmp.GetRGBAView().CopyFrom(s.map, 0, 0, [](const Tile &t) {
                            return TileColor(t.type);
                        });
                        if(bmp.ExportPNG(path)) {
                            s.infoText = "Exported " + std::to_string(bmp.GetWidth()) + "x" +
                                         std::to_string(bmp.GetHeight()) + " PNG (" +
                                         std::to_string(Gorgon::Filesystem::Size(path)) + " B) to " + path;
                            Gorgon::OS::Open(path);
                        }
                        else {
                            s.infoText = "ExportPNG failed: " + path;
                        }
                    }
                    catch(const std::exception &ex) {
                        s.infoText = std::string("Export error: ") + ex.what();
                    }
                    refresh();
                });
                h.panel.AddUnder(btn);
            };
            op.getCode = [](const AppState &) {
                return
                    "// Copy a Tile grid directly into a Bitmap's RGBA GridView (zero temp grid)\n"
                    "Graphics::Bitmap bmp(map.GetSize(), Graphics::ColorMode::RGBA);\n"
                    "bmp.GetRGBAView().CopyFrom(map, 0, 0, [](const Tile &t) {\n"
                    "    return TileColor(t.type);\n"
                    "});\n"
                    "bmp.ExportPNG(\"example_map.png\");";
            };
            sc.operations.push_back(std::move(op));
        }

        return sc;
    }

}
