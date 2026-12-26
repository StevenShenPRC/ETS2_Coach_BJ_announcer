#include "voices.hpp"
#include "config_json.hpp"
#include <fstream>
#include <memory>
#include <array>
#define DR_FLAC_IMPLEMENTATION
#define DR_FLAC_NO_STDIO
#define DR_FLAC_NO_OGG
#include "../vendor/dr_flac.h"

namespace coach::voices {
namespace {
using wire::require;
constexpr size_t budget = 128 * 1024 * 1024;
constexpr auto crc_table = [] {
    std::array<unsigned,256> table{};
    for (unsigned i=0; i<256; ++i) {
        unsigned n=i;
        for (int j=0; j<8; ++j) n=(n>>1)^((n&1)?0xedb88320u:0);
        table[i]=n;
    }
    return table;
}();

struct Entry { size_t offset, size; };
struct Pack {
    fs::path directory;
    std::ifstream stream;
    std::string memory;
    std::map<std::string,Entry> entries;

    std::string read(size_t offset, size_t size) {
        if (!memory.empty()) return memory.substr(offset,size);
        std::string data(size,0);
        stream.seekg(offset);
        require(bool(stream.read(data.data(),size)));
        return data;
    }

    Pack(const fs::path& root, const std::string& id, size_t available)
        : directory(root/id), stream(root/(id+".bjvoice.zip"),std::ios::binary|std::ios::ate) {
        const auto length=stream.tellg();
        require(length>=22 && length<=512*1024*1024);
        const size_t total=static_cast<size_t>(length);
        if (total<=available) {
            memory=read(0,total);
            stream.close();
        }
        // Version 1 is a single-disk Store ZIP with known sizes and no descriptors.
        auto word=[](const std::string& s,size_t i) {
            return unsigned(uint8_t(s.at(i))) | (unsigned(uint8_t(s.at(i+1)))<<8);
        };
        auto dword=[&](const std::string& s,size_t i) { return word(s,i)|(word(s,i+2)<<16); };
        auto end=read(total-22,22);
        require(dword(end,0)==0x06054b50 && !dword(end,4) && !word(end,20));
        const auto count=word(end,10);
        size_t central=dword(end,16), local=0;
        require(count<=10000 && count==word(end,8) && central+dword(end,12)==total-22);
        const auto start=central;
        for (unsigned i=0; i<count; ++i) {
            auto header=read(central,46);
            const size_t size=dword(header,24), n=word(header,28);
            require(dword(header,0)==0x02014b50 && dword(header,42)==local && n && n<=512
                    && !(word(header,8)&~0x800u) && !word(header,10)
                    && size==dword(header,20) && size<=16*1024*1024);
            auto name=read(central+46,n);
            central+=46+n+word(header,30)+word(header,32);
            auto h=read(local,30);
            require(dword(h,0)==0x04034b50 && h.substr(6,20)==header.substr(8,20)
                    && read(local+30,n)==name);
            local+=30+n+word(h,28);
            require(local+size<=start && entries.emplace(name,Entry{local,size}).second);
            auto data=read(local,size);
            unsigned crc=~0u;
            for (unsigned char ch:data) crc=crc_table[(crc^ch)&255]^(crc>>8);
            require(~crc==dword(header,16));
            if (name.starts_with("audio/")) require(name.ends_with(".flac") && data.starts_with("fLaC"));
            local+=size;
        }
        require(local==start && central==total-22 && entries.contains("README.txt"));
        auto manifest=wire::Reader(file("manifest.json")).parse();
        require(wire::Reader(manifest.at("id")).text()==id);
        auto catalog=wire::Reader(file("catalog.json")).parse();
        auto clips=wire::Reader(catalog.at("clips")).parse();
        require(catalog.at("schema")=="1" && !clips.empty() && clips.size()+3==entries.size());
        for (const auto& [key, info]:clips) {
            require(key.find("..")==std::string::npos && key.find_first_not_of(
                "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_./-")==std::string::npos
                && !key.starts_with('/') && entries.contains("audio/"+key+".flac"));
        }
    }
    std::string file(const std::string& name) {
        auto entry=entries.at(name);
        return read(entry.offset,entry.size);
    }
};

// Only the announcement worker owns these handles. Queued playback owns its PCM.
thread_local std::unique_ptr<Pack> active, fallback;
Pack* lookup(const fs::path& root,const std::string& id) {
    if (active && active->directory==root/id) return active.get();
    if (fallback && fallback->directory==root/id) return fallback.get();
    std::error_code ec;
    if (!fs::is_regular_file(root/(id+".bjvoice.zip"),ec)) return nullptr;
    try {
        fallback=std::make_unique<Pack>(root,id,0);
        return fallback.get();
    } catch (const std::exception&) { return nullptr; }
}
}

bool select(const fs::path& root,const std::string& id) {
    try {
        if (fs::is_regular_file(root/(id+".bjvoice.zip"))) {
            active=std::make_unique<Pack>(root,id,budget-(active?active->memory.size():0));
        } else {
            if (active && !fs::is_directory(root/id)) return false;
            active.reset();
        }
        fallback.reset();
        return true;
    } catch (const std::exception&) { return false; }
}

std::vector<fs::path> list(const fs::path& root,const std::string& id,const std::string& folder) {
    std::vector<fs::path> files;
    if (auto pack=lookup(root,id)) {
        const auto prefix="audio/"+folder+"/";
        for (const auto& [key, entry]:pack->entries)
            if (key.starts_with(prefix) && key.find('/',prefix.size())==std::string::npos)
                files.push_back((pack->directory/key.substr(6)).replace_extension(".wav"));
    }
    return files;
}

std::vector<int16_t> decode(const fs::path& path,size_t limit,unsigned& rate) {
    auto dir=path.parent_path();
    while (!dir.empty() && dir!=dir.root_path() && dir.filename()!="audio") dir=dir.parent_path();
    if (dir.filename()!="audio") return {};
    auto relative=path.lexically_relative(dir);
    auto id=relative.begin()->string();
    if (id!="xiaolijun" && id!="xiaoyuan" && id!="bj-en") return {};
    auto pack=lookup(dir,id);
    if (!pack) return {};
    auto key="audio/"+path.lexically_relative(pack->directory).replace_extension(".flac").generic_string();
    if (!pack->entries.contains(key)) return {};
    try {
        auto bytes=pack->file(key);
        std::unique_ptr<drflac,decltype(&drflac_close)> decoder(
            drflac_open_memory(bytes.data(),bytes.size(),nullptr),drflac_close);
        if (!decoder || decoder->channels!=1 || decoder->bitsPerSample!=16) return {};
        rate=decoder->sampleRate;
        if (rate!=22050 && rate!=44100 && rate!=48000) return {};
        const auto frames=decoder->totalPCMFrameCount;
        if (!frames || frames>limit*rate/22050) return {};
        std::vector<int16_t> samples(frames);
        if (drflac_read_pcm_frames_s16(decoder.get(),frames,samples.data())!=frames) return {};
        return samples;
    } catch (const std::exception&) { return {}; }
}
}
