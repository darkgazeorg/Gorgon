#include "Grid.h"
#include "File.h"
#include "../Encoding/LZMA.h"

namespace Gorgon::Resource {

    Grid *Grid::LoadResource(std::weak_ptr<File>, std::shared_ptr<Reader> reader, unsigned long size) {
        auto grid = new Grid;
        if(!grid->load(reader, size, false)) {
            delete grid;
            return nullptr;
        }
        return grid;
    }

    void Grid::clearReader() {
        if(reader) {
            reader->NoLongerNeeded();
            reader.reset();
        }
    }

    void Grid::ensureLoaded() {
        if(!isloaded) {
            if(!Load()) {
                throw std::runtime_error("Grid resource data is not loaded");
            }
        }
    }

    bool Grid::Load() {
        if(isloaded) return true;
        if(!reader) return false;
        if(!reader->TryOpen()) return false;

        reader->Seek(entrypoint - 4);
        const auto chunkSize = reader->ReadChunkSize();
        const bool ret = load(reader, chunkSize, true);

        if(ret && isloaded) {
            clearReader();
        }
        return ret && isloaded;
    }

    bool Grid::load(std::shared_ptr<Reader> r, unsigned long totalsize, bool forceload) {
        bool shouldLoad = false;
        auto target = r->Target(totalsize);
        entrypoint = r->Tell();

        while(!target) {
            const auto gid = r->ReadGID();
            const auto chunkSize = r->ReadChunkSize();

            if(gid == GID::Grid_Props) {
                formatVersion = r->ReadUInt32();
                const int w = r->ReadInt32();
                const int h = r->ReadInt32();
                size = {w, h};
                storageFormat = static_cast<StorageFormat>(r->ReadUInt8());
                compression = r->ReadGID();
                r->ReadUInt32(); // uncompressed size (metadata)
                lateloading = r->ReadBool();
                typeTag = r->ReadString();

                shouldLoad = !lateloading || forceload;
                if(!shouldLoad) {
                    r->KeepOpen();
                    this->reader = r;
                    isloaded = false;
                }
            }
            else if(gid == GID::Grid_Data) {
                if(shouldLoad) {
                    data.resize(chunkSize);
                    if(chunkSize > 0) {
                        r->ReadArray(data.data(), chunkSize);
                    }
                    isloaded = true;
                }
                else {
                    r->EatChunk(chunkSize);
                }
            }
            else if(gid == GID::Grid_Cmp_Data) {
                if(shouldLoad) {
                    data.clear();
                    if(chunkSize > 0) {
                        Encoding::Lzma.Decode(r->GetStream(), data, chunkSize);
                    }
                    isloaded = true;
                }
                else {
                    r->EatChunk(chunkSize);
                }
            }
            else {
                if(!r->ReadCommonChunk(*this, gid, chunkSize)) {
                    Utils::ASSERT_FALSE("Unknown chunk: " + String::From(gid));
                    r->EatChunk(chunkSize);
                }
            }
        }

        return true;
    }

    void Grid::save(Writer &writer) const {
        if(!isloaded) {
            throw std::runtime_error("Cannot save unloaded Grid resource");
        }

        auto start = writer.WriteObjectStart(this);

        auto propStart = writer.WriteChunkStart(GID::Grid_Props);
        writer.WriteUInt32(formatVersion);
        writer.WriteInt32(size.Width);
        writer.WriteInt32(size.Height);
        writer.WriteUInt8(static_cast<uint8_t>(storageFormat));
        writer.WriteGID(compression);
        writer.WriteUInt32(static_cast<uint32_t>(data.size()));
        writer.WriteBool(lateloading);
        writer.WriteStringWithSize(typeTag);
        writer.WriteEnd(propStart);

        if(compression == GID::None) {
            writer.WriteChunkHeader(GID::Grid_Data, static_cast<unsigned long>(data.size()));
            if(!data.empty()) {
                writer.WriteVector(data);
            }
        }
        else if(compression == GID::LZMA) {
            if(data.empty()) {
                writer.WriteChunkHeader(GID::Grid_Cmp_Data, 0);
            }
            else {
                auto dataStart = writer.WriteChunkStart(GID::Grid_Cmp_Data);
                Encoding::Lzma.Encode(data, writer.GetStream());
                writer.WriteEnd(dataStart);
            }
        }
        else {
            throw std::runtime_error("Unknown compression mode: " + String::From(compression));
        }

        writer.WriteEnd(start);
    }

}
