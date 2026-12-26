#pragma once
#include <zlib.h>
#include <algorithm>
#include <cstdint>
#include <sstream>
#include <string>
#include <string_view>

struct Snapshot {
    static constexpr size_t maxRaw = 16 * 1024 * 1024, maxPacked = 1024 * 1024;
    static constexpr size_t chunk = 4096;
    int track = 0, song = 0, length = 0;
    std::string name, songs, effects, level;

    std::string pack() const {
        std::string raw = std::to_string(track)+" "+std::to_string(song)+" "+std::to_string(length)
            +"\n"+name+"\n"+songs+"\n"+effects+"\n"+level;
        if (raw.size() > maxRaw) return {};
        uLongf size = maxPacked;
        std::string out(size, 0);
        if (compress2(reinterpret_cast<Bytef*>(out.data()), &size,
            reinterpret_cast<Bytef const*>(raw.data()), raw.size(), 5) != Z_OK) return {};
        out.resize(size);
        return out;
    }

    bool unpack(std::string const& bytes) {
        if (bytes.empty() || bytes.size() > maxPacked) return false;
        uLongf size = maxRaw;
        std::string raw(size, 0);
        if (uncompress(reinterpret_cast<Bytef*>(raw.data()), &size,
            reinterpret_cast<Bytef const*>(bytes.data()), bytes.size()) != Z_OK) return false;
        raw.resize(size);
        if (raw.find('\0') != std::string::npos) return false;
        std::istringstream input(std::move(raw));
        if (!(input >> track >> song >> length) || input.get() != '\n' ||
            track < 0 || track > 1000 || song < 0 || length < 0 || length > 5 ||
            !std::getline(input,name) || name.size() > 128 ||
            !std::getline(input,songs) || !std::getline(input,effects) ||
            songs.size()+effects.size() > 65536 ||
            (songs+effects).find_first_not_of("0123456789,") != std::string::npos ||
            !std::getline(input,level,'\0') || !level.starts_with("k") ||
            level.find_first_of("\r\n") != std::string::npos) return false;
        auto sep = level.find(';');
        if (sep == std::string::npos || level.find(',') > sep) return false;
        size_t count = 0;
        while (sep+1 < level.size()) {
            auto start = sep+1;
            sep = level.find(';',start);
            if (sep == std::string::npos) sep = level.size();
            if (sep == start) continue;
            if (++count > 200000 || sep-start > 16384 ||
                level.compare(start,2,"1,") || level.find(',',start+2) >= sep) return false;
        }
        return true;
    }
};

// Stop-and-wait download. Retries repeat an offset, never append a chunk twice.
struct Download {
    std::string data;
    size_t total = 0;
    bool done() const { return total && data.size() == total; }
    bool append(size_t offset, size_t size, std::string_view bytes) {
        if (!size || size > Snapshot::maxPacked || (total && size != total) ||
            offset != data.size() || offset >= size ||
            bytes.size() != std::min(Snapshot::chunk, size-offset)) return false;
        total = size;
        data.append(bytes);
        return true;
    }
};
