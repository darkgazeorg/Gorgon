#pragma once

#include "Base.h"
#include "../Containers/Grid.h"
#include "../Containers/Grid/JSON.h"
#include "../Geometry/Bounds.h"
#include "../Geometry/Margin.h"
#include "../Geometry/Point.h"
#include "../Geometry/Rectangle.h"
#include "../Geometry/Size.h"
#include "../TMP.h"
#include "../Types.h"

#include <cstdint>
#include <cstring>
#include <limits>
#include <memory>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

namespace Gorgon::Resource {

    class File;
    class Reader;

    // =========================================================================
    // Portable Binary Buffer Writer / Reader
    // =========================================================================

    /// Lightweight portable little-endian binary writer targeting a `std::vector<Byte>`.
    /// Supports fixed-width integers, IEEE-754 floats/doubles, LEB128/ZigZag VarInts,
    /// and length-prefixed UTF-8 strings.
    class GridBinaryWriter {
    public:
        explicit GridBinaryWriter(std::vector<Byte> &buffer) : buffer(buffer) {}

        void WriteBool(bool v) { WriteUInt8(v ? 1 : 0); }

        void WriteUInt8(uint8_t v) { buffer.push_back(static_cast<Byte>(v)); }

        void WriteInt8(int8_t v) { WriteUInt8(static_cast<uint8_t>(v)); }

        void WriteUInt16(uint16_t v) {
            buffer.push_back(static_cast<Byte>(v & 0xFFu));
            buffer.push_back(static_cast<Byte>((v >> 8) & 0xFFu));
        }

        void WriteInt16(int16_t v) { WriteUInt16(static_cast<uint16_t>(v)); }

        void WriteUInt32(uint32_t v) {
            buffer.push_back(static_cast<Byte>(v & 0xFFu));
            buffer.push_back(static_cast<Byte>((v >> 8) & 0xFFu));
            buffer.push_back(static_cast<Byte>((v >> 16) & 0xFFu));
            buffer.push_back(static_cast<Byte>((v >> 24) & 0xFFu));
        }

        void WriteInt32(int32_t v) { WriteUInt32(static_cast<uint32_t>(v)); }

        void WriteUInt64(uint64_t v) {
            for(int i = 0; i < 8; ++i) {
                buffer.push_back(static_cast<Byte>((v >> (i * 8)) & 0xFFu));
            }
        }

        void WriteInt64(int64_t v) { WriteUInt64(static_cast<uint64_t>(v)); }

        void WriteFloat(float v) {
            uint32_t bits = 0;
            std::memcpy(&bits, &v, sizeof(bits));
            WriteUInt32(bits);
        }

        void WriteDouble(double v) {
            uint64_t bits = 0;
            std::memcpy(&bits, &v, sizeof(bits));
            WriteUInt64(bits);
        }

        /// Writes an unsigned 64-bit integer using unsigned LEB128 encoding.
        void WriteVarUInt(uint64_t v) {
            while(v >= 0x80u) {
                buffer.push_back(static_cast<Byte>((v & 0x7Fu) | 0x80u));
                v >>= 7;
            }
            buffer.push_back(static_cast<Byte>(v));
        }

        /// Writes a signed 64-bit integer using ZigZag + unsigned LEB128 encoding.
        void WriteVarInt(int64_t v) {
            const uint64_t uv = static_cast<uint64_t>(v);
            const uint64_t zigzag = (uv << 1) ^ static_cast<uint64_t>(v >> 63);
            WriteVarUInt(zigzag);
        }

        /// Writes a UTF-8 string prefixed by its VarUInt byte length.
        void WriteString(const std::string &s) {
            WriteVarUInt(static_cast<uint64_t>(s.size()));
            if(!s.empty()) {
                const auto *p = reinterpret_cast<const Byte *>(s.data());
                buffer.insert(buffer.end(), p, p + s.size());
            }
        }

    private:
        std::vector<Byte> &buffer;
    };

    /// Bounds-checked portable little-endian binary reader over a `std::vector<Byte>`.
    class GridBinaryReader {
    public:
        explicit GridBinaryReader(const std::vector<Byte> &buffer)
            : data(buffer.data()), size(buffer.size()), pos(0) {}

        bool IsAtEnd() const noexcept { return pos >= size; }

        size_t Remaining() const noexcept { return pos < size ? size - pos : 0; }

        bool ReadBool() {
            const uint8_t v = ReadUInt8();
            return v != 0;
        }

        uint8_t ReadUInt8() {
            require(1);
            return static_cast<uint8_t>(data[pos++]);
        }

        int8_t ReadInt8() { return static_cast<int8_t>(ReadUInt8()); }

        uint16_t ReadUInt16() {
            require(2);
            const uint16_t v = static_cast<uint16_t>(data[pos]) |
                               static_cast<uint16_t>(uint16_t(data[pos + 1]) << 8);
            pos += 2;
            return v;
        }

        int16_t ReadInt16() { return static_cast<int16_t>(ReadUInt16()); }

        uint32_t ReadUInt32() {
            require(4);
            uint32_t v = 0;
            for(int i = 0; i < 4; ++i) {
                v |= static_cast<uint32_t>(data[pos + i]) << (i * 8);
            }
            pos += 4;
            return v;
        }

        int32_t ReadInt32() { return static_cast<int32_t>(ReadUInt32()); }

        uint64_t ReadUInt64() {
            require(8);
            uint64_t v = 0;
            for(int i = 0; i < 8; ++i) {
                v |= static_cast<uint64_t>(data[pos + i]) << (i * 8);
            }
            pos += 8;
            return v;
        }

        int64_t ReadInt64() { return static_cast<int64_t>(ReadUInt64()); }

        float ReadFloat() {
            const uint32_t bits = ReadUInt32();
            float v = 0.0f;
            std::memcpy(&v, &bits, sizeof(v));
            return v;
        }

        double ReadDouble() {
            const uint64_t bits = ReadUInt64();
            double v = 0.0;
            std::memcpy(&v, &bits, sizeof(v));
            return v;
        }

        /// Reads an unsigned 64-bit integer encoded with unsigned LEB128.
        uint64_t ReadVarUInt() {
            uint64_t result = 0;
            unsigned shift = 0;
            for(int i = 0; i < 10; ++i) {
                const uint8_t byte = ReadUInt8();
                if(shift == 63 && byte > 1) {
                    throw std::runtime_error("Corrupt Grid resource: VarUInt overflow");
                }
                result |= static_cast<uint64_t>(byte & 0x7Fu) << shift;
                if((byte & 0x80u) == 0) {
                    return result;
                }
                shift += 7;
            }
            throw std::runtime_error("Corrupt Grid resource: VarUInt exceeds 64 bits");
        }

        /// Reads a signed 64-bit integer encoded with ZigZag + unsigned LEB128.
        int64_t ReadVarInt() {
            const uint64_t z = ReadVarUInt();
            return static_cast<int64_t>((z >> 1) ^ (~(z & 1u) + 1u));
        }

        /// Reads a length-prefixed UTF-8 string.
        std::string ReadString() {
            const uint64_t len = ReadVarUInt();
            if(len > Remaining()) {
                throw std::runtime_error("Corrupt Grid resource: string length exceeds payload");
            }
            std::string s(reinterpret_cast<const char *>(data + pos), static_cast<size_t>(len));
            pos += static_cast<size_t>(len);
            return s;
        }

    private:
        void require(size_t n) const {
            if(n > Remaining()) {
                throw std::runtime_error("Corrupt Grid resource: unexpected end of payload");
            }
        }

        const Byte *data;
        size_t size;
        size_t pos;
    };

    // =========================================================================
    // Resource::Grid
    // =========================================================================

    /**
     * Type-erased binary resource for storing 2D grids inside Gorgon `.gor` resource files.
     *
     * Features:
     * - Auto-narrowing fixed-width storage for flat integral/enum grids (`UInt8`..`Int64`)
     *   and multi-layer `std::vector<IntOrEnum>` grids (`VectorInt`).
     * - Portable VarInt / little-endian encoding for `DefineStructMembers` reflected structs,
     *   `std::vector<T>`, `std::string`, and Geometry types.
     * - Optional `Traits_::WriteBinary`/`ReadBinary` and member `WriteBinary`/`ReadBinary` hooks,
     *   plus custom lambda overloads on `FromGrid` / `ToGrid`.
     * - Default `GID::LZMA` compression and optional late loading (mirroring `Resource::Blob`).
     * - Convenience `ImportJSON` / `ExportJSON` bridges to `Containers/Grid/JSON.h`.
     */
    class Grid : public Base {
    public:
        /// Compact binary encoding format stored in `Grid_Props`.
        enum class StorageFormat : uint8_t {
            Custom    = 0,  ///< VarInt / custom hook / reflected struct / string / geometry stream
            Bool      = 1,  ///< 1 byte per bool
            UInt8     = 2,
            Int8      = 3,
            UInt16    = 4,
            Int16     = 5,
            UInt32    = 6,
            Int32     = 7,
            UInt64    = 8,
            Int64     = 9,
            Float32   = 10,
            Float64   = 11,
            VectorInt = 12, ///< Header `[lenFmt: u8][valFmt: u8]` followed by compact vectors
        };

        /// Creates an empty grid resource.
        Grid() = default;

        /// Destroys the grid resource.
        virtual ~Grid() = default;

        /// Returns `GID::Grid` (`0x04030000`).
        virtual GID::Type GetGID() const override { return GID::Grid; }

        /// Returns the dimensions of the stored grid.
        Geometry::Size GetSize() const noexcept { return size; }

        /// Returns the width of the stored grid.
        int GetWidth() const noexcept { return size.Width; }

        /// Returns the height of the stored grid.
        int GetHeight() const noexcept { return size.Height; }

        /// Returns the binary storage format selected for the payload.
        StorageFormat GetStorageFormat() const noexcept { return storageFormat; }

        /// Returns the compression mode (`GID::None` or `GID::LZMA`).
        GID::Type GetCompression() const noexcept { return compression; }

        /// Sets the compression mode (`GID::None` or `GID::LZMA`).
        void SetCompression(GID::Type comp) noexcept { compression = comp; }

        /// Returns whether late loading is enabled when saved to a resource file.
        bool GetLateLoading() const noexcept { return lateloading; }

        /// Enables or disables late loading when saved to a resource file.
        void SetLateLoading(bool late) noexcept { lateloading = late; }

        /// Returns the user/format version tag stored in `Grid_Props` (defaults to `1`).
        uint32_t GetFormatVersion() const noexcept { return formatVersion; }

        /// Sets the user/format version tag stored in `Grid_Props`.
        void SetFormatVersion(uint32_t version) noexcept { formatVersion = version; }

        /// Returns the optional type tag string stored in `Grid_Props`.
        const std::string &GetTypeTag() const noexcept { return typeTag; }

        /// Sets the optional type tag string stored in `Grid_Props`.
        void SetTypeTag(const std::string &tag) { typeTag = tag; }

        /// Returns true if the binary payload is currently loaded in memory.
        bool IsLoaded() const noexcept { return isloaded; }

        /// Returns the raw uncompressed payload buffer.
        const std::vector<Byte> &GetRawData() const noexcept { return data; }

        /// Loads the payload from disk if late-loaded. Returns true if loaded.
        bool Load();

        /// Releases the uncompressed payload buffer from memory.
        virtual void Discard() override {
            std::vector<Byte> empty;
            data.swap(empty);
            isloaded = false;
        }

        /// Encodes a `GridView<const T_, Traits_>` into this resource.
        template<class T_, class Traits_>
        void FromGrid(Containers::GridView<const T_, Traits_> view);

        /// Encodes a mutable `GridView<T_, Traits_>` into this resource.
        template<class T_, class Traits_, std::enable_if_t<!std::is_const_v<T_>, int> = 0>
        void FromGrid(Containers::GridView<T_, Traits_> view) {
            FromGrid(Containers::GridView<const T_, Traits_>(view));
        }

        /// Encodes a `Containers::Grid<T_, Traits_>` into this resource.
        template<class T_, class Traits_>
        void FromGrid(const Containers::Grid<T_, Traits_> &grid) {
            FromGrid(grid.GetView());
        }

        /// Encodes a `GridView<const T_, Traits_>` using a custom writer callable `fn(GridBinaryWriter &, const T_ &)`.
        template<class T_, class Traits_, class WriteFn_>
        void FromGrid(Containers::GridView<const T_, Traits_> view, WriteFn_ &&writerFn);

        /// Encodes a mutable `GridView<T_, Traits_>` using a custom writer callable.
        template<class T_, class Traits_, class WriteFn_, std::enable_if_t<!std::is_const_v<T_>, int> = 0>
        void FromGrid(Containers::GridView<T_, Traits_> view, WriteFn_ &&writerFn) {
            FromGrid(Containers::GridView<const T_, Traits_>(view), std::forward<WriteFn_>(writerFn));
        }

        /// Encodes a `Containers::Grid<T_, Traits_>` using a custom writer callable.
        template<class T_, class Traits_, class WriteFn_>
        void FromGrid(const Containers::Grid<T_, Traits_> &grid, WriteFn_ &&writerFn) {
            FromGrid(grid.GetView(), std::forward<WriteFn_>(writerFn));
        }

        /// Decodes the stored payload into a `Containers::Grid<T_, Traits_>`.
        /// Triggers `Load()` automatically if late-loaded. Throws `std::runtime_error` on format or range mismatch.
        template<class T_, class Traits_ = Containers::GridTraits<T_>>
        Containers::Grid<T_, Traits_> ToGrid();

        /// Decodes the stored payload using a custom reader callable `fn(GridBinaryReader &)` returning `T_`.
        template<class T_, class Traits_ = Containers::GridTraits<T_>, class ReadFn_>
        Containers::Grid<T_, Traits_> ToGrid(ReadFn_ &&readerFn);

        /// Loads a JSON grid file (via `Containers/Grid/JSON.h`) and encodes it into this resource.
        template<class T_, class Traits_ = Containers::GridTraits<T_>>
        void ImportJSON(const std::string &path) {
            auto grid = Containers::LoadJSON<T_, Traits_>(path);
            FromGrid(grid);
        }

        /// Loads a JSON grid file using a custom cell deserializer callable and encodes it into this resource.
        template<class T_, class Traits_ = Containers::GridTraits<T_>, class Conv_>
        void ImportJSON(const std::string &path, Conv_ &&conv) {
            auto grid = Containers::LoadJSON<T_, Traits_>(path, std::forward<Conv_>(conv));
            FromGrid(grid);
        }

        /// Decodes this resource as `Containers::Grid<T_, Traits_>` and writes it to a JSON file.
        template<class T_, class Traits_ = Containers::GridTraits<T_>>
        void ExportJSON(const std::string &path, int indent = 0) {
            auto grid = ToGrid<T_, Traits_>();
            Containers::SaveJSON(grid, path, indent);
        }

        /// Decodes this resource and writes it to a JSON file using a custom cell serializer callable.
        template<class T_, class Traits_ = Containers::GridTraits<T_>, class Conv_>
        void ExportJSON(const std::string &path, Conv_ &&conv, int indent = 0) {
            auto grid = ToGrid<T_, Traits_>();
            Containers::SaveJSON(grid, path, std::forward<Conv_>(conv), indent);
        }

        /// Resource loader registered with `File::Loaders` for `GID::Grid`.
        static Grid *LoadResource(std::weak_ptr<File> file, std::shared_ptr<Reader> reader, unsigned long size);

    protected:
        bool load(std::shared_ptr<Reader> reader, unsigned long totalsize, bool forceload);

        virtual void save(Writer &writer) const override;

    private:
        void clearReader();
        void ensureLoaded();

        Geometry::Size size{0, 0};
        StorageFormat storageFormat = StorageFormat::Custom;
        GID::Type compression = GID::LZMA;
        uint32_t formatVersion = 1;
        std::string typeTag;
        bool lateloading = false;
        bool isloaded = true;
        unsigned long entrypoint = 0;
        std::shared_ptr<Reader> reader;
        std::vector<Byte> data;
    };

    /// @cond INTERNAL
    namespace internal {

        // --- Trait helpers ---

        template<class T_, bool = std::is_enum_v<T_>>
        struct IntOrEnumBase {
            static constexpr bool value = false;
        };

        template<class T_>
        struct IntOrEnumBase<T_, true> {
            static constexpr bool value = true;
            using type = std::underlying_type_t<T_>;
        };

        template<class T_>
        struct IntOrEnumBase<T_, false> {
            static constexpr bool value = std::is_integral_v<T_> && !std::is_same_v<T_, bool>;
            using type = T_;
        };

        template<class T_>
        struct IsStdVector : std::false_type {};

        template<class E_, class A_>
        struct IsStdVector<std::vector<E_, A_>> : std::true_type {
            using ElementType = E_;
        };

        template<class T_, bool = IsStdVector<T_>::value>
        struct IsVectorOfIntOrEnum : std::false_type {};

        template<class T_>
        struct IsVectorOfIntOrEnum<T_, true>
            : std::bool_constant<IntOrEnumBase<typename IsStdVector<T_>::ElementType>::value> {};

        template<class T_>
        struct IsBasicPoint : std::false_type {};
        template<class U_>
        struct IsBasicPoint<Geometry::basic_Point<U_>> : std::true_type {};

        template<class T_>
        struct IsBasicSize : std::false_type {};
        template<class U_>
        struct IsBasicSize<Geometry::basic_Size<U_>> : std::true_type {};

        template<class T_>
        struct IsBasicRectangle : std::false_type {};
        template<class U_>
        struct IsBasicRectangle<Geometry::basic_Rectangle<U_>> : std::true_type {};

        template<class T_>
        struct IsBasicBounds : std::false_type {};
        template<class U_>
        struct IsBasicBounds<Geometry::basic_Bounds<U_>> : std::true_type {};

        template<class T_>
        struct IsBasicMargin : std::false_type {};
        template<class U_>
        struct IsBasicMargin<Geometry::basic_Margin<U_>> : std::true_type {};

        template<class Traits_, class T_, class = void>
        struct HasTraitsWriteBinary : std::false_type {};
        template<class Traits_, class T_>
        struct HasTraitsWriteBinary<Traits_, T_, std::void_t<decltype(Traits_::WriteBinary(std::declval<GridBinaryWriter &>(), std::declval<const T_ &>()))>>
            : std::true_type {};

        template<class Traits_, class T_, class = void>
        struct HasTraitsReadBinary : std::false_type {};
        template<class Traits_, class T_>
        struct HasTraitsReadBinary<Traits_, T_, std::void_t<decltype(Traits_::ReadBinary(std::declval<GridBinaryReader &>()))>>
            : std::is_convertible<decltype(Traits_::ReadBinary(std::declval<GridBinaryReader &>())), T_> {};

        template<class T_, class = void>
        struct HasMemberWriteBinary : std::false_type {};
        template<class T_>
        struct HasMemberWriteBinary<T_, std::void_t<decltype(std::declval<const T_ &>().WriteBinary(std::declval<GridBinaryWriter &>()))>>
            : std::true_type {};

        template<class T_, class = void>
        struct HasStaticReadBinary : std::false_type {};
        template<class T_>
        struct HasStaticReadBinary<T_, std::void_t<decltype(T_::ReadBinary(std::declval<GridBinaryReader &>()))>>
            : std::is_convertible<decltype(T_::ReadBinary(std::declval<GridBinaryReader &>())), T_> {};

        template<class T_, class = void>
        struct HasBinaryReflection : std::false_type {};
        template<class T_>
        struct HasBinaryReflection<T_, std::enable_if_t<T_::ReflectionType::IsGorgonReflection>>
            : std::true_type {};

        // --- Compact integer format helpers ---

        inline Grid::StorageFormat PickUnsignedFormat(uint64_t maxVal) noexcept {
            if(maxVal <= std::numeric_limits<uint8_t>::max())  return Grid::StorageFormat::UInt8;
            if(maxVal <= std::numeric_limits<uint16_t>::max()) return Grid::StorageFormat::UInt16;
            if(maxVal <= std::numeric_limits<uint32_t>::max()) return Grid::StorageFormat::UInt32;
            return Grid::StorageFormat::UInt64;
        }

        inline Grid::StorageFormat PickSignedFormat(int64_t minVal, int64_t maxVal) noexcept {
            if(minVal >= 0) {
                return PickUnsignedFormat(static_cast<uint64_t>(maxVal));
            }
            if(minVal >= std::numeric_limits<int8_t>::min() && maxVal <= std::numeric_limits<int8_t>::max()) {
                return Grid::StorageFormat::Int8;
            }
            if(minVal >= std::numeric_limits<int16_t>::min() && maxVal <= std::numeric_limits<int16_t>::max()) {
                return Grid::StorageFormat::Int16;
            }
            if(minVal >= std::numeric_limits<int32_t>::min() && maxVal <= std::numeric_limits<int32_t>::max()) {
                return Grid::StorageFormat::Int32;
            }
            return Grid::StorageFormat::Int64;
        }

        inline bool IsIntegralStorageFormat(Grid::StorageFormat fmt) noexcept {
            using F = Grid::StorageFormat;
            return fmt == F::Bool || fmt == F::UInt8 || fmt == F::Int8 ||
                   fmt == F::UInt16 || fmt == F::Int16 ||
                   fmt == F::UInt32 || fmt == F::Int32 ||
                   fmt == F::UInt64 || fmt == F::Int64;
        }

        inline void WriteCompactInt(GridBinaryWriter &w, Grid::StorageFormat fmt, bool isNegative, uint64_t uval, int64_t sval) {
            using F = Grid::StorageFormat;
            (void)isNegative;
            switch(fmt) {
                case F::Bool:   w.WriteBool(uval != 0); break;
                case F::UInt8:  w.WriteUInt8(static_cast<uint8_t>(uval)); break;
                case F::Int8:   w.WriteInt8(static_cast<int8_t>(sval)); break;
                case F::UInt16: w.WriteUInt16(static_cast<uint16_t>(uval)); break;
                case F::Int16:  w.WriteInt16(static_cast<int16_t>(sval)); break;
                case F::UInt32: w.WriteUInt32(static_cast<uint32_t>(uval)); break;
                case F::Int32:  w.WriteInt32(static_cast<int32_t>(sval)); break;
                case F::UInt64: w.WriteUInt64(uval); break;
                case F::Int64:  w.WriteInt64(sval); break;
                default: throw std::runtime_error("Invalid compact integral storage format");
            }
        }

        struct DecodedInt {
            bool isSigned = false;
            int64_t s = 0;
            uint64_t u = 0;
        };

        inline DecodedInt ReadCompactInt(GridBinaryReader &r, Grid::StorageFormat fmt) {
            using F = Grid::StorageFormat;
            DecodedInt d;
            switch(fmt) {
                case F::Bool:   d.u = r.ReadBool() ? 1u : 0u; return d;
                case F::UInt8:  d.u = r.ReadUInt8(); return d;
                case F::Int8:   d.isSigned = true; d.s = r.ReadInt8(); return d;
                case F::UInt16: d.u = r.ReadUInt16(); return d;
                case F::Int16:  d.isSigned = true; d.s = r.ReadInt16(); return d;
                case F::UInt32: d.u = r.ReadUInt32(); return d;
                case F::Int32:  d.isSigned = true; d.s = r.ReadInt32(); return d;
                case F::UInt64: d.u = r.ReadUInt64(); return d;
                case F::Int64:  d.isSigned = true; d.s = r.ReadInt64(); return d;
                default: throw std::runtime_error("Invalid compact integral storage format in Grid resource");
            }
        }

        template<class TargetT_>
        TargetT_ CheckedCastInt(const DecodedInt &d) {
            if constexpr (std::is_same_v<TargetT_, bool>) {
                return d.isSigned ? (d.s != 0) : (d.u != 0);
            }
            else {
                using BaseInt = typename IntOrEnumBase<TargetT_>::type;
                if constexpr (std::is_signed_v<BaseInt>) {
                    const int64_t lo = static_cast<int64_t>(std::numeric_limits<BaseInt>::min());
                    const int64_t hi = static_cast<int64_t>(std::numeric_limits<BaseInt>::max());
                    if(d.isSigned) {
                        if(d.s < lo || d.s > hi) {
                            throw std::runtime_error("Grid resource value out of range for target signed type");
                        }
                        return static_cast<TargetT_>(static_cast<BaseInt>(d.s));
                    }
                    else {
                        if(d.u > static_cast<uint64_t>(hi)) {
                            throw std::runtime_error("Grid resource unsigned value exceeds target signed type");
                        }
                        return static_cast<TargetT_>(static_cast<BaseInt>(d.u));
                    }
                }
                else {
                    const uint64_t hi = static_cast<uint64_t>(std::numeric_limits<BaseInt>::max());
                    if(d.isSigned) {
                        if(d.s < 0 || static_cast<uint64_t>(d.s) > hi) {
                            throw std::runtime_error("Grid resource signed value out of range for target unsigned type");
                        }
                        return static_cast<TargetT_>(static_cast<BaseInt>(d.s));
                    }
                    else {
                        if(d.u > hi) {
                            throw std::runtime_error("Grid resource unsigned value exceeds target unsigned type");
                        }
                        return static_cast<TargetT_>(static_cast<BaseInt>(d.u));
                    }
                }
            }
        }

        // --- Recursive generic binary serialization ---

        template<class T_, class Traits_>
        void WriteBinaryValue(GridBinaryWriter &w, const T_ &val);

        template<class T_, class Traits_>
        T_ ReadBinaryValue(GridBinaryReader &r);

        template<class T_, class Traits_, class R_, int IND_>
        void WriteReflectedMember(GridBinaryWriter &w, const T_ &val, const R_ &) {
            using MType = typename R_::template Member<IND_>::Type;
            WriteBinaryValue<MType, Containers::GridTraits<MType>>(w, val.*(R_::template Member<IND_>::MemberPointer()));
        }

        template<class T_, class Traits_, class R_, int... S_>
        void WriteReflectedStruct(GridBinaryWriter &w, const T_ &val, const R_ &ref, TMP::Sequence<S_...>) {
            (void)std::initializer_list<int>{(WriteReflectedMember<T_, Traits_, R_, S_>(w, val, ref), 0)...};
        }

        template<class T_, class Traits_, class R_, int IND_>
        void ReadReflectedMember(GridBinaryReader &r, T_ &val, const R_ &) {
            using MType = typename R_::template Member<IND_>::Type;
            val.*(R_::template Member<IND_>::MemberPointer()) = ReadBinaryValue<MType, Containers::GridTraits<MType>>(r);
        }

        template<class T_, class Traits_, class R_, int... S_>
        void ReadReflectedStruct(GridBinaryReader &r, T_ &val, const R_ &ref, TMP::Sequence<S_...>) {
            (void)std::initializer_list<int>{(ReadReflectedMember<T_, Traits_, R_, S_>(r, val, ref), 0)...};
        }

        template<class T_, class Traits_>
        void WriteBinaryValue(GridBinaryWriter &w, const T_ &val) {
            if constexpr (HasTraitsWriteBinary<Traits_, T_>::value) {
                Traits_::WriteBinary(w, val);
            }
            else if constexpr (HasMemberWriteBinary<T_>::value) {
                val.WriteBinary(w);
            }
            else if constexpr (HasBinaryReflection<T_>::value) {
                using R = typename T_::ReflectionType;
                WriteReflectedStruct<T_, Traits_, R>(w, val, T_::Reflection(), typename TMP::Generate<R::MemberCount>::Type());
            }
            else if constexpr (IsStdVector<T_>::value) {
                using E = typename IsStdVector<T_>::ElementType;
                w.WriteVarUInt(static_cast<uint64_t>(val.size()));
                for(const auto &elem : val) {
                    WriteBinaryValue<E, Containers::GridTraits<E>>(w, elem);
                }
            }
            else if constexpr (std::is_same_v<T_, bool>) {
                w.WriteBool(val);
            }
            else if constexpr (std::is_same_v<T_, float>) {
                w.WriteFloat(val);
            }
            else if constexpr (std::is_same_v<T_, double>) {
                w.WriteDouble(val);
            }
            else if constexpr (std::is_same_v<T_, std::string>) {
                w.WriteString(val);
            }
            else if constexpr (IntOrEnumBase<T_>::value) {
                using BaseInt = typename IntOrEnumBase<T_>::type;
                if constexpr (std::is_signed_v<BaseInt>) {
                    w.WriteVarInt(static_cast<int64_t>(static_cast<BaseInt>(val)));
                }
                else {
                    w.WriteVarUInt(static_cast<uint64_t>(static_cast<BaseInt>(val)));
                }
            }
            else if constexpr (IsBasicPoint<T_>::value) {
                WriteBinaryValue<decltype(val.X), Containers::GridTraits<std::decay_t<decltype(val.X)>>>(w, val.X);
                WriteBinaryValue<decltype(val.Y), Containers::GridTraits<std::decay_t<decltype(val.Y)>>>(w, val.Y);
            }
            else if constexpr (IsBasicSize<T_>::value) {
                WriteBinaryValue<std::decay_t<decltype(val.Width)>, Containers::GridTraits<std::decay_t<decltype(val.Width)>>>(w, val.Width);
                WriteBinaryValue<std::decay_t<decltype(val.Height)>, Containers::GridTraits<std::decay_t<decltype(val.Height)>>>(w, val.Height);
            }
            else if constexpr (IsBasicRectangle<T_>::value) {
                WriteBinaryValue<std::decay_t<decltype(val.X)>, Containers::GridTraits<std::decay_t<decltype(val.X)>>>(w, val.X);
                WriteBinaryValue<std::decay_t<decltype(val.Y)>, Containers::GridTraits<std::decay_t<decltype(val.Y)>>>(w, val.Y);
                WriteBinaryValue<std::decay_t<decltype(val.Width)>, Containers::GridTraits<std::decay_t<decltype(val.Width)>>>(w, val.Width);
                WriteBinaryValue<std::decay_t<decltype(val.Height)>, Containers::GridTraits<std::decay_t<decltype(val.Height)>>>(w, val.Height);
            }
            else if constexpr (IsBasicBounds<T_>::value || IsBasicMargin<T_>::value) {
                WriteBinaryValue<std::decay_t<decltype(val.Left)>, Containers::GridTraits<std::decay_t<decltype(val.Left)>>>(w, val.Left);
                WriteBinaryValue<std::decay_t<decltype(val.Top)>, Containers::GridTraits<std::decay_t<decltype(val.Top)>>>(w, val.Top);
                WriteBinaryValue<std::decay_t<decltype(val.Right)>, Containers::GridTraits<std::decay_t<decltype(val.Right)>>>(w, val.Right);
                WriteBinaryValue<std::decay_t<decltype(val.Bottom)>, Containers::GridTraits<std::decay_t<decltype(val.Bottom)>>>(w, val.Bottom);
            }
            else {
                static_assert(std::is_same_v<T_, void>, "Unsupported element type for Resource::Grid binary serialization. Add DefineStructMembers, WriteBinary/ReadBinary, or a custom lambda.");
            }
        }

        template<class T_, class Traits_>
        T_ ReadBinaryValue(GridBinaryReader &r) {
            if constexpr (HasTraitsReadBinary<Traits_, T_>::value) {
                return Traits_::ReadBinary(r);
            }
            else if constexpr (HasStaticReadBinary<T_>::value) {
                return T_::ReadBinary(r);
            }
            else if constexpr (HasBinaryReflection<T_>::value) {
                T_ result{};
                using R = typename T_::ReflectionType;
                ReadReflectedStruct<T_, Traits_, R>(r, result, T_::Reflection(), typename TMP::Generate<R::MemberCount>::Type());
                return result;
            }
            else if constexpr (IsStdVector<T_>::value) {
                using E = typename IsStdVector<T_>::ElementType;
                const uint64_t count = r.ReadVarUInt();
                T_ result;
                result.reserve(static_cast<size_t>(count));
                for(uint64_t i = 0; i < count; ++i) {
                    result.push_back(ReadBinaryValue<E, Containers::GridTraits<E>>(r));
                }
                return result;
            }
            else if constexpr (std::is_same_v<T_, bool>) {
                return r.ReadBool();
            }
            else if constexpr (std::is_same_v<T_, float>) {
                return r.ReadFloat();
            }
            else if constexpr (std::is_same_v<T_, double>) {
                return r.ReadDouble();
            }
            else if constexpr (std::is_same_v<T_, std::string>) {
                return r.ReadString();
            }
            else if constexpr (IntOrEnumBase<T_>::value) {
                using BaseInt = typename IntOrEnumBase<T_>::type;
                DecodedInt d;
                if constexpr (std::is_signed_v<BaseInt>) {
                    d.isSigned = true;
                    d.s = r.ReadVarInt();
                }
                else {
                    d.u = r.ReadVarUInt();
                }
                return CheckedCastInt<T_>(d);
            }
            else if constexpr (IsBasicPoint<T_>::value) {
                using U = std::decay_t<decltype(std::declval<T_>().X)>;
                const U x = ReadBinaryValue<U, Containers::GridTraits<U>>(r);
                const U y = ReadBinaryValue<U, Containers::GridTraits<U>>(r);
                return T_{x, y};
            }
            else if constexpr (IsBasicSize<T_>::value) {
                using U = std::decay_t<decltype(std::declval<T_>().Width)>;
                const U w = ReadBinaryValue<U, Containers::GridTraits<U>>(r);
                const U h = ReadBinaryValue<U, Containers::GridTraits<U>>(r);
                return T_{w, h};
            }
            else if constexpr (IsBasicRectangle<T_>::value) {
                using U = std::decay_t<decltype(std::declval<T_>().X)>;
                const U x = ReadBinaryValue<U, Containers::GridTraits<U>>(r);
                const U y = ReadBinaryValue<U, Containers::GridTraits<U>>(r);
                const U w = ReadBinaryValue<U, Containers::GridTraits<U>>(r);
                const U h = ReadBinaryValue<U, Containers::GridTraits<U>>(r);
                return T_{x, y, w, h};
            }
            else if constexpr (IsBasicBounds<T_>::value || IsBasicMargin<T_>::value) {
                using U = std::decay_t<decltype(std::declval<T_>().Left)>;
                const U l = ReadBinaryValue<U, Containers::GridTraits<U>>(r);
                const U t = ReadBinaryValue<U, Containers::GridTraits<U>>(r);
                const U ri = ReadBinaryValue<U, Containers::GridTraits<U>>(r);
                const U b = ReadBinaryValue<U, Containers::GridTraits<U>>(r);
                return T_{l, t, ri, b};
            }
            else {
                static_assert(std::is_same_v<T_, void>, "Unsupported element type for Resource::Grid binary deserialization. Add DefineStructMembers, WriteBinary/ReadBinary, or a custom lambda.");
                return T_{};
            }
        }

    }
    /// @endcond

    // =========================================================================
    // Resource::Grid Template Definitions
    // =========================================================================

    template<class T_, class Traits_>
    void Grid::FromGrid(Containers::GridView<const T_, Traits_> view) {
        using RawT = std::remove_const_t<T_>;
        clearReader();
        size = view.GetSize();
        data.clear();
        isloaded = true;

        const int w = size.Width;
        const int h = size.Height;
        const bool hasCustomHook = internal::HasTraitsWriteBinary<Traits_, RawT>::value ||
                                   internal::HasMemberWriteBinary<RawT>::value;

        GridBinaryWriter writer(data);

        if constexpr (std::is_same_v<RawT, bool>) {
            if(!hasCustomHook) {
                storageFormat = StorageFormat::Bool;
                data.reserve(size_t(w) * size_t(h));
                for(int y = 0; y < h; ++y) {
                    for(int x = 0; x < w; ++x) {
                        writer.WriteBool(view(x, y));
                    }
                }
                return;
            }
        }
        else if constexpr (std::is_same_v<RawT, float>) {
            if(!hasCustomHook) {
                storageFormat = StorageFormat::Float32;
                data.reserve(size_t(w) * size_t(h) * 4);
                for(int y = 0; y < h; ++y) {
                    for(int x = 0; x < w; ++x) {
                        writer.WriteFloat(view(x, y));
                    }
                }
                return;
            }
        }
        else if constexpr (std::is_same_v<RawT, double>) {
            if(!hasCustomHook) {
                storageFormat = StorageFormat::Float64;
                data.reserve(size_t(w) * size_t(h) * 8);
                for(int y = 0; y < h; ++y) {
                    for(int x = 0; x < w; ++x) {
                        writer.WriteDouble(view(x, y));
                    }
                }
                return;
            }
        }
        else if constexpr (internal::IntOrEnumBase<RawT>::value) {
            if(!hasCustomHook) {
                using BaseInt = typename internal::IntOrEnumBase<RawT>::type;
                if(w == 0 || h == 0) {
                    storageFormat = StorageFormat::UInt8;
                    return;
                }
                auto [minElm, maxElm] = view.MinMax();
                if constexpr (std::is_signed_v<BaseInt>) {
                    const int64_t mn = static_cast<int64_t>(static_cast<BaseInt>(minElm));
                    const int64_t mx = static_cast<int64_t>(static_cast<BaseInt>(maxElm));
                    storageFormat = internal::PickSignedFormat(mn, mx);
                    for(int y = 0; y < h; ++y) {
                        for(int x = 0; x < w; ++x) {
                            const int64_t v = static_cast<int64_t>(static_cast<BaseInt>(view(x, y)));
                            internal::WriteCompactInt(writer, storageFormat, v < 0, static_cast<uint64_t>(v), v);
                        }
                    }
                }
                else {
                    const uint64_t mx = static_cast<uint64_t>(static_cast<BaseInt>(maxElm));
                    storageFormat = internal::PickUnsignedFormat(mx);
                    for(int y = 0; y < h; ++y) {
                        for(int x = 0; x < w; ++x) {
                            const uint64_t v = static_cast<uint64_t>(static_cast<BaseInt>(view(x, y)));
                            internal::WriteCompactInt(writer, storageFormat, false, v, static_cast<int64_t>(v));
                        }
                    }
                }
                return;
            }
        }
        else if constexpr (internal::IsVectorOfIntOrEnum<RawT>::value) {
            if(!hasCustomHook) {
                using ElemT = typename internal::IsStdVector<RawT>::ElementType;
                using BaseInt = typename internal::IntOrEnumBase<ElemT>::type;
                storageFormat = StorageFormat::VectorInt;
                if(w == 0 || h == 0) {
                    return;
                }

                uint64_t maxLen = 0;
                bool hasAny = false;
                int64_t minSigned = 0;
                int64_t maxSigned = 0;
                uint64_t maxUnsigned = 0;

                for(int y = 0; y < h; ++y) {
                    for(int x = 0; x < w; ++x) {
                        const auto &vec = view(x, y);
                        if(vec.size() > maxLen) {
                            maxLen = static_cast<uint64_t>(vec.size());
                        }
                        for(const auto &elem : vec) {
                            if constexpr (std::is_signed_v<BaseInt>) {
                                const int64_t v = static_cast<int64_t>(static_cast<BaseInt>(elem));
                                if(!hasAny) {
                                    minSigned = maxSigned = v;
                                    hasAny = true;
                                }
                                else {
                                    if(v < minSigned) minSigned = v;
                                    if(v > maxSigned) maxSigned = v;
                                }
                            }
                            else {
                                const uint64_t v = static_cast<uint64_t>(static_cast<BaseInt>(elem));
                                if(!hasAny || v > maxUnsigned) {
                                    maxUnsigned = v;
                                    hasAny = true;
                                }
                            }
                        }
                    }
                }

                const StorageFormat lenFmt = internal::PickUnsignedFormat(maxLen);
                const StorageFormat valFmt = !hasAny
                    ? StorageFormat::UInt8
                    : (std::is_signed_v<BaseInt>
                        ? internal::PickSignedFormat(minSigned, maxSigned)
                        : internal::PickUnsignedFormat(maxUnsigned));

                writer.WriteUInt8(static_cast<uint8_t>(lenFmt));
                writer.WriteUInt8(static_cast<uint8_t>(valFmt));

                for(int y = 0; y < h; ++y) {
                    for(int x = 0; x < w; ++x) {
                        const auto &vec = view(x, y);
                        const uint64_t len = static_cast<uint64_t>(vec.size());
                        internal::WriteCompactInt(writer, lenFmt, false, len, static_cast<int64_t>(len));
                        for(const auto &elem : vec) {
                            if constexpr (std::is_signed_v<BaseInt>) {
                                const int64_t v = static_cast<int64_t>(static_cast<BaseInt>(elem));
                                internal::WriteCompactInt(writer, valFmt, v < 0, static_cast<uint64_t>(v), v);
                            }
                            else {
                                const uint64_t v = static_cast<uint64_t>(static_cast<BaseInt>(elem));
                                internal::WriteCompactInt(writer, valFmt, false, v, static_cast<int64_t>(v));
                            }
                        }
                    }
                }
                return;
            }
        }

        storageFormat = StorageFormat::Custom;
        for(int y = 0; y < h; ++y) {
            for(int x = 0; x < w; ++x) {
                internal::WriteBinaryValue<RawT, Traits_>(writer, view(x, y));
            }
        }
    }

    template<class T_, class Traits_, class WriteFn_>
    void Grid::FromGrid(Containers::GridView<const T_, Traits_> view, WriteFn_ &&writerFn) {
        clearReader();
        size = view.GetSize();
        storageFormat = StorageFormat::Custom;
        data.clear();
        isloaded = true;

        GridBinaryWriter writer(data);
        for(int y = 0; y < size.Height; ++y) {
            for(int x = 0; x < size.Width; ++x) {
                writerFn(writer, view(x, y));
            }
        }
    }

    template<class T_, class Traits_>
    Containers::Grid<T_, Traits_> Grid::ToGrid() {
        ensureLoaded();
        const int w = size.Width;
        const int h = size.Height;
        Containers::Grid<T_, Traits_> result(w, h);
        if(w == 0 || h == 0) {
            return result;
        }

        GridBinaryReader r(data);
        const bool hasCustomHook = internal::HasTraitsReadBinary<Traits_, T_>::value ||
                                   internal::HasStaticReadBinary<T_>::value;

        if constexpr (std::is_same_v<T_, bool>) {
            if(!hasCustomHook && internal::IsIntegralStorageFormat(storageFormat)) {
                for(int y = 0; y < h; ++y) {
                    for(int x = 0; x < w; ++x) {
                        result(x, y) = internal::CheckedCastInt<bool>(internal::ReadCompactInt(r, storageFormat));
                    }
                }
                if(!r.IsAtEnd()) {
                    throw std::runtime_error("Corrupt Grid resource: trailing bytes after payload");
                }
                return result;
            }
        }
        else if constexpr (std::is_same_v<T_, float>) {
            if(!hasCustomHook && storageFormat == StorageFormat::Float32) {
                for(int y = 0; y < h; ++y) {
                    for(int x = 0; x < w; ++x) {
                        result(x, y) = r.ReadFloat();
                    }
                }
                if(!r.IsAtEnd()) {
                    throw std::runtime_error("Corrupt Grid resource: trailing bytes after payload");
                }
                return result;
            }
        }
        else if constexpr (std::is_same_v<T_, double>) {
            if(!hasCustomHook && storageFormat == StorageFormat::Float64) {
                for(int y = 0; y < h; ++y) {
                    for(int x = 0; x < w; ++x) {
                        result(x, y) = r.ReadDouble();
                    }
                }
                if(!r.IsAtEnd()) {
                    throw std::runtime_error("Corrupt Grid resource: trailing bytes after payload");
                }
                return result;
            }
        }
        else if constexpr (internal::IntOrEnumBase<T_>::value) {
            if(!hasCustomHook && internal::IsIntegralStorageFormat(storageFormat)) {
                for(int y = 0; y < h; ++y) {
                    for(int x = 0; x < w; ++x) {
                        result(x, y) = internal::CheckedCastInt<T_>(internal::ReadCompactInt(r, storageFormat));
                    }
                }
                if(!r.IsAtEnd()) {
                    throw std::runtime_error("Corrupt Grid resource: trailing bytes after payload");
                }
                return result;
            }
        }
        else if constexpr (internal::IsVectorOfIntOrEnum<T_>::value) {
            if(!hasCustomHook && storageFormat == StorageFormat::VectorInt) {
                using ElemT = typename internal::IsStdVector<T_>::ElementType;
                const auto lenFmt = static_cast<StorageFormat>(r.ReadUInt8());
                const auto valFmt = static_cast<StorageFormat>(r.ReadUInt8());
                if(!internal::IsIntegralStorageFormat(lenFmt) || !internal::IsIntegralStorageFormat(valFmt)) {
                    throw std::runtime_error("Corrupt Grid resource: invalid VectorInt sub-format");
                }
                for(int y = 0; y < h; ++y) {
                    for(int x = 0; x < w; ++x) {
                        const uint64_t len = internal::CheckedCastInt<uint64_t>(internal::ReadCompactInt(r, lenFmt));
                        T_ vec;
                        vec.reserve(static_cast<size_t>(len));
                        for(uint64_t i = 0; i < len; ++i) {
                            vec.push_back(internal::CheckedCastInt<ElemT>(internal::ReadCompactInt(r, valFmt)));
                        }
                        result(x, y) = std::move(vec);
                    }
                }
                if(!r.IsAtEnd()) {
                    throw std::runtime_error("Corrupt Grid resource: trailing bytes after payload");
                }
                return result;
            }
        }

        if(storageFormat != StorageFormat::Custom) {
            throw std::runtime_error("Grid resource storage format does not match requested element type");
        }

        for(int y = 0; y < h; ++y) {
            for(int x = 0; x < w; ++x) {
                result(x, y) = internal::ReadBinaryValue<T_, Traits_>(r);
            }
        }
        if(!r.IsAtEnd()) {
            throw std::runtime_error("Corrupt Grid resource: trailing bytes after payload");
        }
        return result;
    }

    template<class T_, class Traits_, class ReadFn_>
    Containers::Grid<T_, Traits_> Grid::ToGrid(ReadFn_ &&readerFn) {
        ensureLoaded();
        const int w = size.Width;
        const int h = size.Height;
        Containers::Grid<T_, Traits_> result(w, h);
        if(w == 0 || h == 0) {
            return result;
        }

        GridBinaryReader r(data);
        for(int y = 0; y < h; ++y) {
            for(int x = 0; x < w; ++x) {
                result(x, y) = readerFn(r);
            }
        }
        if(!r.IsAtEnd()) {
            throw std::runtime_error("Corrupt Grid resource: trailing bytes after payload");
        }
        return result;
    }

}
