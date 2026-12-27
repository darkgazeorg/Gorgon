#pragma once

#include "../Grid.h"
#include "../../Encoding/JSON.h"

#include <fstream>
#include <string>
#include <type_traits>
#include <utility>

namespace Gorgon::Containers {

    /// @cond INTERNAL
    namespace internal {

        template<class Traits_, class T_, class = void>
        struct HasTraitsToJSON : std::false_type {};

        template<class Traits_, class T_>
        struct HasTraitsToJSON<Traits_, T_, std::void_t<decltype(Traits_::ToJSON(std::declval<const T_ &>()))>>
            : std::is_convertible<decltype(Traits_::ToJSON(std::declval<const T_ &>())), Encoding::JSON::Value> {};

        template<class Traits_, class T_, class = void>
        struct HasTraitsFromJSON : std::false_type {};

        template<class Traits_, class T_>
        struct HasTraitsFromJSON<Traits_, T_, std::void_t<decltype(Traits_::FromJSON(std::declval<const Encoding::JSON::Value &>()))>>
            : std::is_convertible<decltype(Traits_::FromJSON(std::declval<const Encoding::JSON::Value &>())), T_> {};

        template<class T_, class = void>
        struct HasMemberToJSON : std::false_type {};

        template<class T_>
        struct HasMemberToJSON<T_, std::void_t<decltype(std::declval<const T_ &>().ToJSON())>>
            : std::is_convertible<decltype(std::declval<const T_ &>().ToJSON()), Encoding::JSON::Value> {};

        template<class T_, class = void>
        struct HasStaticFromJSON : std::false_type {};

        template<class T_>
        struct HasStaticFromJSON<T_, std::void_t<decltype(T_::FromJSON(std::declval<const Encoding::JSON::Value &>()))>>
            : std::is_convertible<decltype(T_::FromJSON(std::declval<const Encoding::JSON::Value &>())), T_> {};

        template<class T_, class = void>
        struct HasGorgonReflection : std::false_type {};

        template<class T_>
        struct HasGorgonReflection<T_, std::enable_if_t<T_::ReflectionType::IsGorgonReflection>>
            : std::true_type {};

        /**
         * Converts a single grid cell to JSON::Value using the highest-priority hook:
         * 1. `Traits_::ToJSON(cell)`
         * 2. `cell.ToJSON()`
         * 3. `Encoding::JSON::Value::FromStruct(cell)` (for `DefineStructMembers` structs)
         * 4. `Encoding::ToValue(cell)` (primitives, bool, string, Geometry, enums)
         */
        template<class T_, class Traits_>
        Encoding::JSON::Value CellToJSON(const T_ &cell) {
            if constexpr (HasTraitsToJSON<Traits_, T_>::value) {
                return Traits_::ToJSON(cell);
            }
            else if constexpr (HasMemberToJSON<T_>::value) {
                return cell.ToJSON();
            }
            else if constexpr (HasGorgonReflection<T_>::value) {
                return Encoding::JSON::Value::FromStruct(cell);
            }
            else {
                return Encoding::ToValue(cell);
            }
        }

        /**
         * Converts a JSON::Value to a single grid cell using the highest-priority hook:
         * 1. `Traits_::FromJSON(val)`
         * 2. `T_::FromJSON(val)`
         * 3. `val.ToStruct<T_>()` (for `DefineStructMembers` structs)
         * 4. `Encoding::FromValue<T_>(val)` (primitives, bool, string, Geometry, enums)
         */
        template<class T_, class Traits_>
        T_ CellFromJSON(const Encoding::JSON::Value &val) {
            if constexpr (HasTraitsFromJSON<Traits_, T_>::value) {
                return Traits_::FromJSON(val);
            }
            else if constexpr (HasStaticFromJSON<T_>::value) {
                return T_::FromJSON(val);
            }
            else if constexpr (HasGorgonReflection<T_>::value) {
                return val.template ToStruct<T_>();
            }
            else {
                return Encoding::FromValue<T_>(val);
            }
        }

        /// Finds a required object field accepting either canonical PascalCase or lowercase key.
        inline const Encoding::JSON::Value &GetRequiredGridField(
            const Encoding::JSON::Object &obj,
            const char *primary,
            const char *fallback
        ) {
            auto it = obj.find(primary);
            if(it != obj.end()) {
                return it->second;
            }
            it = obj.find(fallback);
            if(it != obj.end()) {
                return it->second;
            }
            throw Encoding::JSON::Error(
                Encoding::JSON::ErrorCode::MissingField,
                primary,
                std::string("Missing required Grid field '") + primary + "'"
            );
        }

        /// Reads and validates a Grid JSON object header and returns (width, height, dataArray).
        inline std::tuple<int, int, const Encoding::JSON::Array &> ParseGridJSONHeader(const Encoding::JSON::Value &val) {
            using Error = Encoding::JSON::Error;
            using ErrorCode = Encoding::JSON::ErrorCode;

            if(!val.IsObject()) {
                throw Error(ErrorCode::TypeMismatch, "Grid JSON value must be an object with Width, Height, and Data fields");
            }

            const auto &obj = std::get<Encoding::JSON::Object>(val.GetVariant());
            const auto &widthVal  = GetRequiredGridField(obj, "Width",  "width");
            const auto &heightVal = GetRequiredGridField(obj, "Height", "height");
            const auto &dataVal   = GetRequiredGridField(obj, "Data",   "data");

            if(!widthVal.IsInteger()) {
                throw Error(ErrorCode::TypeMismatch, "Width", "Grid 'Width' must be an integer");
            }
            if(!heightVal.IsInteger()) {
                throw Error(ErrorCode::TypeMismatch, "Height", "Grid 'Height' must be an integer");
            }
            if(!dataVal.IsArray()) {
                throw Error(ErrorCode::TypeMismatch, "Data", "Grid 'Data' must be a 2D array");
            }

            const int width  = widthVal.Get<int>();
            const int height = heightVal.Get<int>();
            if(width < 0 || height < 0) {
                throw Error(ErrorCode::Generic, "Grid dimensions must be non-negative");
            }

            const auto &rows = std::get<Encoding::JSON::Array>(dataVal.GetVariant());
            if(rows.size() != size_t(height)) {
                throw Error(
                    ErrorCode::Generic,
                    "Data",
                    "Grid 'Data' row count (" + std::to_string(rows.size()) +
                    ") does not match Height (" + std::to_string(height) + ")"
                );
            }

            return {width, height, rows};
        }

    }
    /// @endcond

    // =========================================================================
    // ToJSON
    // =========================================================================

    /**
     * Encodes a GridView as a JSON object:
     * `{"Width": w, "Height": h, "Data": [[row0...], [row1...], ...]}`.
     *
     * Cell conversion uses `Traits_::ToJSON`, `cell.ToJSON()`, `FromStruct` (for
     * reflected structs), or `Encoding::ToValue` in that priority order.
     */
    template<class T_, class Traits_>
    Encoding::JSON::Value ToJSON(GridView<const T_, Traits_> view) {
        const int w = view.GetWidth();
        const int h = view.GetHeight();

        Encoding::JSON::Array rows;
        rows.reserve(size_t(h));
        for(int y = 0; y < h; ++y) {
            Encoding::JSON::Array row;
            row.reserve(size_t(w));
            for(int x = 0; x < w; ++x) {
                row.push_back(internal::CellToJSON<T_, Traits_>(view(x, y)));
            }
            rows.push_back(Encoding::JSON::Value(std::move(row)));
        }

        Encoding::JSON::Object obj;
        obj["Width"]  = Encoding::JSON::Value(w);
        obj["Height"] = Encoding::JSON::Value(h);
        obj["Data"]   = Encoding::JSON::Value(std::move(rows));
        return Encoding::JSON::Value(std::move(obj));
    }

    /// Encodes a mutable GridView as a JSON object.
    template<class T_, class Traits_, std::enable_if_t<!std::is_const_v<T_>, int> = 0>
    Encoding::JSON::Value ToJSON(GridView<T_, Traits_> view) {
        return ToJSON(GridView<const T_, Traits_>(view));
    }

    /// Encodes a Grid as a JSON object.
    template<class T_, class Traits_>
    Encoding::JSON::Value ToJSON(const Grid<T_, Traits_> &grid) {
        return ToJSON(grid.GetView());
    }

    /**
     * Encodes a GridView as a JSON object using a custom cell serializer callable.
     * Supports `(Point, const T_&)`, `(int x, int y, const T_&)`, or `(const T_&)`.
     */
    template<class T_, class Traits_, class Conv_>
    Encoding::JSON::Value ToJSON(GridView<const T_, Traits_> view, Conv_ &&conv) {
        const int w = view.GetWidth();
        const int h = view.GetHeight();

        Encoding::JSON::Array rows;
        rows.reserve(size_t(h));
        for(int y = 0; y < h; ++y) {
            Encoding::JSON::Array row;
            row.reserve(size_t(w));
            for(int x = 0; x < w; ++x) {
                row.push_back(internal::InvokeCellConverter(conv, Geometry::Point{x, y}, view(x, y)));
            }
            rows.push_back(Encoding::JSON::Value(std::move(row)));
        }

        Encoding::JSON::Object obj;
        obj["Width"]  = Encoding::JSON::Value(w);
        obj["Height"] = Encoding::JSON::Value(h);
        obj["Data"]   = Encoding::JSON::Value(std::move(rows));
        return Encoding::JSON::Value(std::move(obj));
    }

    /// Encodes a mutable GridView as a JSON object using a custom cell serializer callable.
    template<class T_, class Traits_, class Conv_, std::enable_if_t<!std::is_const_v<T_>, int> = 0>
    Encoding::JSON::Value ToJSON(GridView<T_, Traits_> view, Conv_ &&conv) {
        return ToJSON(GridView<const T_, Traits_>(view), std::forward<Conv_>(conv));
    }

    /// Encodes a Grid as a JSON object using a custom cell serializer callable.
    template<class T_, class Traits_, class Conv_>
    Encoding::JSON::Value ToJSON(const Grid<T_, Traits_> &grid, Conv_ &&conv) {
        return ToJSON(grid.GetView(), std::forward<Conv_>(conv));
    }

    // =========================================================================
    // GridFromJSON / FromJSON
    // =========================================================================

    /**
     * Decodes a Grid from a JSON object (`Width`/`Height`/`Data`, case-insensitive
     * PascalCase or lowercase). Throws `Encoding::JSON::Error` on schema or element mismatch.
     *
     * Cell conversion uses `Traits_::FromJSON`, `T_::FromJSON`, `val.ToStruct<T_>()`
     * (for reflected structs), or `Encoding::FromValue<T_>` in that priority order.
     */
    template<class T_, class Traits_ = GridTraits<T_>>
    Grid<T_, Traits_> GridFromJSON(const Encoding::JSON::Value &val) {
        auto [w, h, rows] = internal::ParseGridJSONHeader(val);
        Grid<T_, Traits_> result(w, h);

        for(int y = 0; y < h; ++y) {
            const auto &rowVal = rows[size_t(y)];
            if(!rowVal.IsArray()) {
                throw Encoding::JSON::Error(
                    Encoding::JSON::ErrorCode::TypeMismatch,
                    "Data",
                    "Grid 'Data' row " + std::to_string(y) + " must be an array"
                );
            }
            const auto &row = std::get<Encoding::JSON::Array>(rowVal.GetVariant());
            if(row.size() != size_t(w)) {
                throw Encoding::JSON::Error(
                    Encoding::JSON::ErrorCode::Generic,
                    "Data",
                    "Grid 'Data' row " + std::to_string(y) + " length (" + std::to_string(row.size()) +
                    ") does not match Width (" + std::to_string(w) + ")"
                );
            }
            for(int x = 0; x < w; ++x) {
                result(x, y) = internal::CellFromJSON<T_, Traits_>(row[size_t(x)]);
            }
        }

        return result;
    }

    /**
     * Decodes a Grid from a JSON object using a custom cell deserializer callable.
     * Supports `(Point, const JSON::Value&)`, `(int x, int y, const JSON::Value&)`,
     * or `(const JSON::Value&)`.
     */
    template<class T_, class Traits_ = GridTraits<T_>, class Conv_>
    Grid<T_, Traits_> GridFromJSON(const Encoding::JSON::Value &val, Conv_ &&conv) {
        auto [w, h, rows] = internal::ParseGridJSONHeader(val);
        Grid<T_, Traits_> result(w, h);

        for(int y = 0; y < h; ++y) {
            const auto &rowVal = rows[size_t(y)];
            if(!rowVal.IsArray()) {
                throw Encoding::JSON::Error(
                    Encoding::JSON::ErrorCode::TypeMismatch,
                    "Data",
                    "Grid 'Data' row " + std::to_string(y) + " must be an array"
                );
            }
            const auto &row = std::get<Encoding::JSON::Array>(rowVal.GetVariant());
            if(row.size() != size_t(w)) {
                throw Encoding::JSON::Error(
                    Encoding::JSON::ErrorCode::Generic,
                    "Data",
                    "Grid 'Data' row " + std::to_string(y) + " length (" + std::to_string(row.size()) +
                    ") does not match Width (" + std::to_string(w) + ")"
                );
            }
            for(int x = 0; x < w; ++x) {
                result(x, y) = internal::InvokeCellConverter(conv, Geometry::Point{x, y}, row[size_t(x)]);
            }
        }

        return result;
    }

    /// Populates an existing Grid from a JSON object. Leaves `grid` unmodified if decoding throws.
    template<class T_, class Traits_>
    void FromJSON(Grid<T_, Traits_> &grid, const Encoding::JSON::Value &val) {
        grid = GridFromJSON<T_, Traits_>(val);
    }

    /// Populates an existing Grid from a JSON object using a custom cell deserializer callable.
    /// Leaves `grid` unmodified if decoding throws.
    template<class T_, class Traits_, class Conv_>
    void FromJSON(Grid<T_, Traits_> &grid, const Encoding::JSON::Value &val, Conv_ &&conv) {
        grid = GridFromJSON<T_, Traits_>(val, std::forward<Conv_>(conv));
    }

    // =========================================================================
    // SaveJSON / LoadJSON
    // =========================================================================

    /// Saves a GridView to a JSON file. Throws `Encoding::JSON::Error` if the file cannot be opened.
    template<class T_, class Traits_>
    void SaveJSON(GridView<const T_, Traits_> view, const std::string &path, int indent = 0) {
        std::ofstream file(path);
        if(!file.is_open()) {
            throw Encoding::JSON::Error(
                Encoding::JSON::ErrorCode::ResourceNotFound,
                "Failed to open file for writing: " + path
            );
        }
        file << Encoding::Json.Encode(ToJSON(view), indent);
        file.flush();
        if(!file) {
            throw Encoding::JSON::Error(
                Encoding::JSON::ErrorCode::Generic,
                "Failed to write JSON data to file: " + path
            );
        }
    }

    /// Saves a mutable GridView to a JSON file.
    template<class T_, class Traits_, std::enable_if_t<!std::is_const_v<T_>, int> = 0>
    void SaveJSON(GridView<T_, Traits_> view, const std::string &path, int indent = 0) {
        SaveJSON(GridView<const T_, Traits_>(view), path, indent);
    }

    /// Saves a Grid to a JSON file.
    template<class T_, class Traits_>
    void SaveJSON(const Grid<T_, Traits_> &grid, const std::string &path, int indent = 0) {
        SaveJSON(grid.GetView(), path, indent);
    }

    /// Saves a GridView to a JSON file using a custom cell serializer callable.
    template<class T_, class Traits_, class Conv_>
    void SaveJSON(GridView<const T_, Traits_> view, const std::string &path, Conv_ &&conv, int indent = 0) {
        std::ofstream file(path);
        if(!file.is_open()) {
            throw Encoding::JSON::Error(
                Encoding::JSON::ErrorCode::ResourceNotFound,
                "Failed to open file for writing: " + path
            );
        }
        file << Encoding::Json.Encode(ToJSON(view, std::forward<Conv_>(conv)), indent);
        file.flush();
        if(!file) {
            throw Encoding::JSON::Error(
                Encoding::JSON::ErrorCode::Generic,
                "Failed to write JSON data to file: " + path
            );
        }
    }

    /// Saves a mutable GridView to a JSON file using a custom cell serializer callable.
    template<class T_, class Traits_, class Conv_, std::enable_if_t<!std::is_const_v<T_>, int> = 0>
    void SaveJSON(GridView<T_, Traits_> view, const std::string &path, Conv_ &&conv, int indent = 0) {
        SaveJSON(GridView<const T_, Traits_>(view), path, std::forward<Conv_>(conv), indent);
    }

    /// Saves a Grid to a JSON file using a custom cell serializer callable.
    template<class T_, class Traits_, class Conv_>
    void SaveJSON(const Grid<T_, Traits_> &grid, const std::string &path, Conv_ &&conv, int indent = 0) {
        SaveJSON(grid.GetView(), path, std::forward<Conv_>(conv), indent);
    }

    /// Loads a Grid from a JSON file into an existing Grid. Leaves `grid` unmodified on error.
    template<class T_, class Traits_>
    void LoadJSON(Grid<T_, Traits_> &grid, const std::string &path) {
        auto val = Encoding::Json.ParseFile(path);
        FromJSON(grid, val);
    }

    /// Loads a Grid from a JSON file into an existing Grid using a custom cell deserializer callable.
    template<class T_, class Traits_, class Conv_>
    void LoadJSON(Grid<T_, Traits_> &grid, const std::string &path, Conv_ &&conv) {
        auto val = Encoding::Json.ParseFile(path);
        FromJSON(grid, val, std::forward<Conv_>(conv));
    }

    /// Loads and returns a new Grid from a JSON file.
    template<class T_, class Traits_ = GridTraits<T_>>
    Grid<T_, Traits_> LoadJSON(const std::string &path) {
        auto val = Encoding::Json.ParseFile(path);
        return GridFromJSON<T_, Traits_>(val);
    }

    /// Loads and returns a new Grid from a JSON file using a custom cell deserializer callable.
    template<class T_, class Traits_ = GridTraits<T_>, class Conv_>
    Grid<T_, Traits_> LoadJSON(const std::string &path, Conv_ &&conv) {
        auto val = Encoding::Json.ParseFile(path);
        return GridFromJSON<T_, Traits_>(val, std::forward<Conv_>(conv));
    }

}

namespace Gorgon::Encoding {

    /// Encoding::ToValue overload forwarding Grid encoding to Containers::ToJSON.
    template<class T_, class Traits_>
    inline JSON::Value ToValue(const Containers::Grid<T_, Traits_> &grid) {
        return Containers::ToJSON(grid);
    }

    /// Encoding::ToValue overload forwarding GridView encoding to Containers::ToJSON.
    template<class T_, class Traits_>
    inline JSON::Value ToValue(Containers::GridView<T_, Traits_> view) {
        return Containers::ToJSON(view);
    }

}
