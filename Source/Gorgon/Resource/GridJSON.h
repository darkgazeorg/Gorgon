#pragma once

#include "Grid.h"
#include "../Containers/Grid/JSON.h"

#include <string>
#include <utility>

namespace Gorgon::Resource {

    /// Loads a JSON grid file (via `Containers/Grid/JSON.h`) and encodes it into `res`.
    template<class T_, class Traits_ = Containers::GridTraits<T_>>
    void ImportJSON(Grid &res, const std::string &path) {
        auto grid = Containers::LoadJSON<T_, Traits_>(path);
        res.FromGrid(grid);
    }

    /// Loads a JSON grid file using a custom cell deserializer callable and encodes it into `res`.
    template<class T_, class Traits_ = Containers::GridTraits<T_>, class Conv_>
    void ImportJSON(Grid &res, const std::string &path, Conv_ &&conv) {
        auto grid = Containers::LoadJSON<T_, Traits_>(path, std::forward<Conv_>(conv));
        res.FromGrid(grid);
    }

    /// Decodes `res` as `Containers::Grid<T_, Traits_>` and writes it to a JSON file.
    template<class T_, class Traits_ = Containers::GridTraits<T_>>
    void ExportJSON(Grid &res, const std::string &path, int indent = 0) {
        auto grid = res.ToGrid<T_, Traits_>();
        Containers::SaveJSON(grid, path, indent);
    }

    /// Decodes `res` and writes it to a JSON file using a custom cell serializer callable.
    template<class T_, class Traits_ = Containers::GridTraits<T_>, class Conv_>
    void ExportJSON(Grid &res, const std::string &path, Conv_ &&conv, int indent = 0) {
        auto grid = res.ToGrid<T_, Traits_>();
        Containers::SaveJSON(grid, path, std::forward<Conv_>(conv), indent);
    }

}
