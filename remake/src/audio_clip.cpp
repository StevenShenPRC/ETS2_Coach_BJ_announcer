#include "voices.hpp"
#include "audio_clip.hpp"

#include <algorithm>
#include <array>
#include <fstream>
#include <utility>
#include <charconv>
#include <sstream>

namespace coach {
namespace {

constexpr std::size_t max_station_samples = 15 * 22050;
constexpr std::size_t max_announcement_samples = 60 * 22050;
constexpr std::size_t pause_samples = 2205;      // 100 ms（原版通用间隔）
constexpr std::size_t short_gap_samples = 1544;  // ~70 ms（同句词元短停顿）
constexpr std::size_t clause_gap_samples = 3308; // ~150 ms（分句/宣传语停顿）
constexpr std::size_t outer_gap_samples = 9923;  // ~450 ms（车内->车外招揽停顿）

std::vector<int16_t> resample(std::vector<int16_t> pcm_data, unsigned rate) {
    if (rate == 22050) return pcm_data;
    // Area-average source samples over each output interval.
    std::vector<std::int16_t> output(pcm_data.size() * 22050 / rate);
    for (size_t i = 0; i < output.size(); ++i) {
        const size_t end = (i + 1) * rate;
        long long sum = 0;
        for (size_t t = i * rate; t < end;) {
            const auto j = t / 22050;
            const auto stop = std::min(end, (j + 1) * 22050);
            sum += static_cast<long long>(pcm_data[j]) * static_cast<int>(stop - t);
            t = stop;
        }
        output[i] = static_cast<std::int16_t>(sum / rate);
    }
    return output;
}

// 资产采用 22,050 Hz 单声道 16-bit 有符号 PCM WAV，对尺寸和块边界做严格上限校验。
std::vector<std::int16_t> wav(const std::filesystem::path& path, int volume,
                              std::size_t max_samples = max_announcement_samples) {
    if (path.empty()) {
        return {};
    }
    std::ifstream input(path, std::ios::binary);
    if (!input) {
        unsigned rate{};
        auto samples = voices::decode(path, max_samples, rate);
        if (samples.empty()) return {};
        for (auto& sample : samples) sample = static_cast<int16_t>(sample * volume / 100);
        return resample(std::move(samples), rate);
    }
    input.seekg(0, std::ios::end);
    const auto size_on_disk = input.tellg();
    if (size_on_disk < 12 || size_on_disk > static_cast<std::streamoff>(max_samples * 5 + 65536)) {
        return {};
    }
    input.seekg(0, std::ios::beg);
    std::vector<unsigned char> bytes(static_cast<std::size_t>(size_on_disk));
    if (!input.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()))) {
        return {};
    }
    const auto tag = [&](std::size_t pos) {
        return std::string_view(reinterpret_cast<const char*>(bytes.data() + pos), 4);
    };
    const auto read16 = [&](std::size_t pos) -> unsigned {
        return bytes[pos] | (static_cast<unsigned>(bytes[pos + 1]) << 8);
    };
    const auto read32 = [&](std::size_t pos) -> std::uint32_t {
        return read16(pos) | (static_cast<std::uint32_t>(read16(pos + 2)) << 16);
    };
    if (tag(0) != "RIFF" || tag(8) != "WAVE" || read32(4) != bytes.size() - 8) {
        return {};
    }
    bool pcm = false;
    unsigned rate = 0;
    for (std::size_t pos = 12; pos + 8 <= bytes.size();) {
        const auto name = tag(pos);
        const std::size_t size = read32(pos + 4);
        pos += 8;
        if (size + (size & 1) > bytes.size() - pos) {
            return {};
        }
        if (name == "fmt " && size >= 16) {
            rate = read32(pos + 4);
            pcm = read16(pos) == 1 && read16(pos + 2) == 1 && (rate == 22050 || rate == 48000 || rate == 44100)
                  && read16(pos + 12) == 2 && read16(pos + 14) == 16;
        } else if (name == "data" && pcm && size && !(size & 1) && size / 2 * 22050 <= max_samples * rate) {
            std::vector<std::int16_t> pcm_data(size / 2);
            for (std::size_t i = 0; i < pcm_data.size(); ++i) {
                const auto word = static_cast<int>(read16(pos + 2 * i));
                const int sample = word < 32768 ? word : word - 65536;
                pcm_data[i] = static_cast<std::int16_t>(sample * volume / 100);
            }
            return resample(std::move(pcm_data), rate);
        }
        pos += size + (size & 1);
    }
    return {};
}

Clip load_family(const std::filesystem::path& directory, Action action,
                 const std::string& station, int volume, bool terminal_before_arrival) {
    const auto name = std::string(action == Action::finish && terminal_before_arrival
        ? "terminal_soon" : action_names[static_cast<std::size_t>(action)]);
    if (!station.empty()) {
        if (auto custom = wav(directory / (name + "." + station + ".wav"), volume);
            !custom.empty()) {
            return {std::move(custom), ClipKind::named};
        }
        const auto parts = directory / "parts";
        auto place = wav(directory / "stations" / (station + ".wav"), volume, max_station_samples);
        if (!place.empty()) {
            auto intro = wav(parts / (name + ".before.wav"), volume);
            auto outro = wav(parts / (name + ".after.wav"), volume);
            const auto between_path = parts / (name + ".between.wav");
            std::error_code error;
            const bool repeats_station = std::filesystem::exists(between_path, error);
            auto between = repeats_station ? wav(between_path, volume) : std::vector<std::int16_t>{};
            const auto total = intro.size() + place.size() + outro.size()
                + pause_samples * (outro.empty() ? 1 : 2)
                + (repeats_station ? between.size() + place.size() + 2 * pause_samples : 0);
            const bool needs_outro = action != Action::next;
            if (!intro.empty() && (!needs_outro || !outro.empty()) && !error
                && (!repeats_station || !between.empty()) && total <= max_announcement_samples) {
                intro.reserve(total);
                const auto append = [&](const auto& part) {
                    if (!part.empty()) {
                        intro.resize(intro.size() + pause_samples, 0);
                        intro.insert(intro.end(), part.begin(), part.end());
                    }
                };
                append(place);
                if (repeats_station) {
                    append(between);
                    append(place);
                }
                append(outro);
                return {std::move(intro), ClipKind::assembled};
            }
        }
    }
    return {wav(directory / (name + ".wav"), volume), ClipKind::generic};
}

struct Segment {
    std::vector<std::int16_t> samples;
    std::size_t gap_before{};
};

std::string_view trim_spaces(std::string_view text) {
    constexpr std::string_view ws{" \t\r\n"};
    const auto first = text.find_first_not_of(ws);
    return first == std::string_view::npos ? std::string_view{}
        : text.substr(first, text.find_last_not_of(ws) - first + 1);
}

std::vector<std::int16_t> load_station_wav(const std::filesystem::path& pack_dir,
                                           std::string_view subdir,
                                           const std::string& station_id,
                                           int volume) {
    if (station_id.empty() || !station_id_valid(station_id)) {
        return {};
    }
    return wav(pack_dir / subdir / (station_id + ".wav"), volume, max_station_samples);
}

std::vector<std::int16_t> load_part(const std::filesystem::path& parts_dir,
                                    std::string_view subdir,
                                    std::string_view stem,
                                    int volume) {
    std::string filename(stem);
    filename += ".wav";
    return wav(parts_dir / subdir / filename, volume);
}

struct TokenRule {
    std::string_view literal;
    std::string_view stem;
};

// 最长前缀匹配的北京公交线路号词元表（UTF-8）
constexpr TokenRule route_token_rules[]{
    {"全国工人先锋号线路", "worker_cn"},
    {"工人先锋号线路", "worker_bj"},
    {"青年文明号线路", "youth_bj"},
    {"全国青年文明号线路", "youth_cn"},
    {"敬老爱老示范线路", "senior_bj"},
    {"全国敬老文明号线路", "senior_cn"},
    {"北京市工人先锋号线路", "worker_bj"},
    {"北京市青年文明号线路", "youth_bj"},
    {"北京市敬老爱老为老示范线路", "senior_bj"},
    {"北京市“敬老、爱老、为老”示范线路", "senior_bj"},
    {"北京市敬老、爱老、为老示范线路", "senior_bj"},
    {"线车", "xian"},
    {"Brt", "brt"},
    {"快速直达专线", "kuai_su_zhi_da_zhuan_xian"},
    {"快速公交", "kuai_su_gong_jiao"},
    {"夜班", "ye_ban"},
    {"快车", "kuai_che"},
    {"区间", "qu_jian"},
    {"专线", "zhuan_xian"},
    {"公交", "gong_jiao"},
    {"brt", "brt"},
    {"BRT", "brt"},
    {"专", "zhuan"},
    {"夜", "ye"},
    {"快", "kuai"},
    {"特", "te"},
    {"路", "lu"},
    {"线", "xian"},
    {"号", "hao"},
    {"通", "tong"},
    {"兴", "xing"},
    {"昌", "chang"},
    {"顺", "shun"},
    {"密", "mi"},
    {"怀", "huai"},
    {"平", "ping"},
    {"延", "yan"},
    {"房", "fang"},
    {"门", "men"},
    {"东", "dong"},
    {"西", "xi"},
    {"南", "nan"},
    {"北", "bei"},
    {"内", "nei"},
    {"外", "wai"},
    {"环", "huan"},
    {"临", "lin"},
    {"微", "wei"},
    {"大", "da"},
    {"高", "gao"},
    {"亦", "yi"},
    {"副", "fu"},
    {"支", "zhi"},
    {"摆", "bai"},
    {"渡", "du"},
    {"０", "d0"}, {"１", "d1"}, {"２", "d2"}, {"３", "d3"}, {"４", "d4"},
    {"５", "d5"}, {"６", "d6"}, {"７", "d7"}, {"８", "d8"}, {"９", "d9"},
    {"0", "d0"}, {"1", "d1"}, {"2", "d2"}, {"3", "d3"}, {"4", "d4"},
    {"5", "d5"}, {"6", "d6"}, {"7", "d7"}, {"8", "d8"}, {"9", "d9"},
};

std::optional<std::vector<std::string>> tokenize_route(std::string_view route) {
    route = trim_spaces(route);
    if (route.empty()) {
        return std::vector<std::string>{};
    }
    std::vector<std::string> tokens;
    std::size_t pos = 0;
    bool adjacent_digit = false;
    while (pos < route.size()) {
        const char ch = route[pos];
        if (ch == ' ' || ch == '\t' || ch == '-' || ch == '_') {
            adjacent_digit = false;
            ++pos;
            continue;
        }
        std::string matched;
        std::size_t consumed = 0;
        for (const auto& rule : route_token_rules) {
            if (route.substr(pos).starts_with(rule.literal)) {
                matched = std::string(rule.stem);
                consumed = rule.literal.size();
                break;
            }
        }
        if (consumed == 0 && ((ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z'))) {
            const char lower = (ch >= 'A' && ch <= 'Z') ? static_cast<char>(ch - 'A' + 'a') : ch;
            matched = std::string(1, lower);
            consumed = 1;
        }
        if (consumed == 0) {
            return std::nullopt;
        }
        // Keep contiguous ASCII/full-width digits together, including leading zeros.
        const bool digit = matched.size() == 2 && matched[0] == 'd'
                           && matched[1] >= '0' && matched[1] <= '9';
        if (digit && adjacent_digit) tokens.back().push_back(matched[1]);
        else if (digit) tokens.emplace_back(1, matched[1]);
        else tokens.push_back(std::move(matched));
        adjacent_digit = digit;
        pos += consumed;
    }
    // Collapse only BRT lines 1–4. Keep any honor and service suffix separate.
    for (std::size_t i = 0; i + 1 < tokens.size(); ++i) {
        if (tokens[i] != "brt" && tokens[i] != "kuai_su_gong_jiao") continue;
        const auto n = tokens[i + 1];
        if (n.size() != 1 || n[0] < '1' || n[0] > '4') continue;
        auto end = i + 2;
        if (end < tokens.size() && tokens[end] == "xian") ++end;
        if (end < tokens.size() && tokens[end] != "qu_jian" && tokens[end] != "kuai_che") continue;
        tokens[i] = "brt" + n;
        tokens.erase(tokens.begin() + i + 1, tokens.begin() + end);
    }
    return tokens;
}

std::string safe_ascii_slug(std::string_view text) {
    std::string slug;
    for (const unsigned char ch : text) {
        if ((ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'z') || ch == '_' || ch == '-') {
            slug.push_back(static_cast<char>(ch));
        } else if (ch >= 'A' && ch <= 'Z') {
            slug.push_back(static_cast<char>(ch - 'A' + 'a'));
        } else {
            return {};
        }
    }
    return slug;
}

std::vector<std::vector<std::int16_t>> load_route_segments(const std::filesystem::path& parts_dir,
                                                           std::string_view route_number,
                                                           int volume, bool allow_default = true) {
    const auto trimmed = trim_spaces(route_number);
    const auto fallback = [&]() -> std::vector<std::vector<std::int16_t>> {
        if (!allow_default) return {};
        auto coach_default = load_part(parts_dir, "route_tokens", "default_coach", volume);
        if (coach_default.empty()) {
            return {};
        }
        std::vector<std::vector<std::int16_t>> list;
        list.push_back(std::move(coach_default));
        return list;
    };
    if (trimmed.empty()) {
        return fallback();
    }
    if (const auto slug = safe_ascii_slug(trimmed); !slug.empty()) {
        if (auto exact = load_part(parts_dir, "route_tokens", "custom_" + slug, volume); !exact.empty()) {
            std::vector<std::vector<std::int16_t>> list;
            list.push_back(std::move(exact));
            return list;
        }
    }
    const auto stems = tokenize_route(trimmed);
    if (!stems || stems->empty()) {
        return fallback();
    }
    std::vector<std::vector<std::int16_t>> loaded;
    loaded.reserve(stems->size());
    bool saw_number = false;
    for (std::size_t i = 0; i < stems->size(); ++i) {
        const auto& stem = (*stems)[i];
        if (stem.front() >= '0' && stem.front() <= '9') {
            // The number clip already says 路. Only infer it for one trailing number.
            const bool has_lu = i + 1 < stems->size() && (*stems)[i + 1] == "lu";
            const bool loop_suffix = i + 3 == stems->size() && (*stems)[i + 2] == "huan"
                                     && ((*stems)[i + 1] == "nei" || (*stems)[i + 1] == "wai");
            const bool implicit_lu = !saw_number && (i + 1 == stems->size() || loop_suffix);
            saw_number = true;
            if ((has_lu || implicit_lu) && stem.size() <= 3 && stem.front() != '0') {
                auto number = load_part(parts_dir, "route_numbers", stem, volume);
                if (!number.empty()) {
                    loaded.push_back(std::move(number));
                    if (has_lu) ++i;
                    continue;
                }
            }
            // Never split 1000 into 100 + 0 or drop significant leading zeros.
            for (char digit : stem) {
                auto part = load_part(parts_dir, "route_tokens", std::string("d") + digit, volume);
                if (part.empty()) return fallback();
                loaded.push_back(std::move(part));
            }
            // A voice without whole-number recordings still needs the implied 路.
            if (implicit_lu && stem.size() <= 3 && stem.front() != '0') {
                auto lu = load_part(parts_dir, "route_tokens", "lu", volume);
                if (!lu.empty()) loaded.push_back(std::move(lu));
            }
            continue;
        }
        auto piece = load_part(parts_dir, "route_tokens", stem, volume);
        if (piece.empty() && stem.size() == 4 && stem.starts_with("brt")) {
            for (const auto& part : {std::string("kuai_su_gong_jiao"), "d" + stem.substr(3), std::string("xian")}) {
                auto old = load_part(parts_dir, "route_tokens", part, volume);
                if (old.empty()) return fallback();
                loaded.push_back(std::move(old));
            }
            continue;
        }
        if (piece.empty() && (stem.starts_with("worker_") || stem.starts_with("youth_") || stem.starts_with("senior_"))) continue;
        if (piece.empty()) {
            return fallback();
        }
        loaded.push_back(std::move(piece));
    }
    return loaded;
}

std::vector<std::int16_t> load_door_audio(const std::filesystem::path& parts_dir,
                                          std::uint32_t doors,
                                          bool boarding,
                                          int volume) {
    const std::uint32_t normalized = (doors == 3 || doors == 4) ? doors : 2;
    const std::string prefix = boarding ? "door_on_" : "door_off_";
    auto chosen = load_part(parts_dir, "doors", prefix + std::to_string(normalized), volume);
    if (chosen.empty() && normalized != 2) {
        chosen = load_part(parts_dir, "doors", prefix + "2", volume);
    }
    return chosen;
}

std::vector<std::int16_t> render_segments(const std::vector<Segment>& segments) {
    std::size_t total = 0;
    for (std::size_t i = 0; i < segments.size(); ++i) {
        if (segments[i].samples.empty()) {
            continue;
        }
        if (total > 0) {
            total += segments[i].gap_before;
        }
        total += segments[i].samples.size();
        if (total > max_announcement_samples) {
            return {};
        }
    }
    if (total == 0) {
        return {};
    }
    std::vector<std::int16_t> output;
    output.reserve(total);
    for (const auto& seg : segments) {
        if (seg.samples.empty()) {
            continue;
        }
        if (!output.empty() && seg.gap_before) {
            output.resize(output.size() + seg.gap_before, 0);
        }
        output.insert(output.end(), seg.samples.begin(), seg.samples.end());
    }
    return output;
}

#include "preset.inc"

Clip load_beijing_broadcast(const std::filesystem::path& audio_root,
                            const BroadcastRequest& request) {
    const auto pack_dir = audio_root / std::string(request.voice_pack);
    const auto parts_dir = pack_dir / "parts";

    auto chime = wav(pack_dir / "chime.wav", request.volume);
    if (chime.empty()) {
        chime = wav(audio_root / "chime.wav", request.volume);
    }

    auto route_segs = load_route_segments(parts_dir, request.route_number, request.volume, false);
    if (route_segs.empty()) route_segs = load_route_segments(audio_root / "xiaoyuan/parts", request.route_number, request.volume, false);
    auto ticket = ticket_audio(audio_root, request);
    if (route_segs.empty() && request.action != Action::welcome && !ticket.empty()) {
        route_segs.push_back(std::move(ticket));
    } else if (route_segs.empty() && ticket.empty()) {
        route_segs = load_route_segments(parts_dir, request.route_number, request.volume);
    }
    auto door_off = load_door_audio(parts_dir, request.doors, false, request.volume);
    auto door_on = load_door_audio(parts_dir, request.doors, true, request.volume);

    const auto push_seg = [](std::vector<Segment>& dst, std::vector<std::int16_t> pcm, std::size_t gap) {
        if (!pcm.empty()) {
            dst.push_back({std::move(pcm), gap});
        }
    };
    const auto push_route = [&](std::vector<Segment>& dst, std::size_t first_gap) {
        for (std::size_t i = 0; i < route_segs.size(); ++i) {
            dst.push_back({route_segs[i], i == 0 ? first_gap : short_gap_samples});
        }
    };

    std::vector<Segment> core;
    if (!chime.empty()) {
        core.push_back({std::move(chime), 0});
    }
    bool assembled = false;

    const auto push_english = [&](std::string_view en_carrier, const std::string& station_id) {
        auto en_place = load_station_wav(pack_dir, "stations_en", station_id, request.volume);
        auto en_intro = load_part(parts_dir, "carriers", en_carrier, request.volume);
        if (!en_place.empty() && !en_intro.empty()) {
            push_seg(core, std::move(en_intro), clause_gap_samples);
            push_seg(core, std::move(en_place), short_gap_samples);
        }
    };

    if (request.action == Action::welcome) {
        const auto& next_id = !request.next_station.empty() ? request.next_station : request.station;
        const auto& term_id = !request.terminal_station.empty() ? request.terminal_station : request.station;
        auto p1 = load_part(parts_dir, "carriers", "welcome-01", request.volume);
        auto p2 = load_part(parts_dir, "carriers", "welcome-02", request.volume);
        auto p3 = load_part(parts_dir, "carriers", "welcome-03", request.volume);
        auto term_zh = station_audio(audio_root, request, term_id);
        auto next_zh = station_audio(audio_root, request, next_id);
        if (!p1.empty() && !p2.empty() && !p3.empty() && (!route_segs.empty() || !ticket.empty())
            && !term_zh.empty() && !next_zh.empty()) {
            push_seg(core, std::move(p1), short_gap_samples);
            push_route(core, short_gap_samples);
            push_seg(core, std::move(ticket), short_gap_samples);
            push_seg(core, std::move(p2), short_gap_samples);
            push_seg(core, std::move(term_zh), short_gap_samples);
            push_seg(core, std::move(p3), short_gap_samples);
            push_seg(core, std::move(next_zh), short_gap_samples);
            push_english("en_next", next_id);
            assembled = true;
        } else {
            auto generic = load_part(parts_dir, "carriers", "generic-02", request.volume);
            if (!p1.empty() && !ticket.empty() && !generic.empty()) {
                push_seg(core, std::move(p1), short_gap_samples);
                push_route(core, short_gap_samples);
                push_seg(core, std::move(ticket), short_gap_samples);
                push_seg(core, std::move(generic), clause_gap_samples);
            } else {
                push_seg(core, load_part(parts_dir, "carriers", "generic-01", request.volume), short_gap_samples);
            }
        }
    } else if (request.action == Action::next) {
        auto prefix = load_part(parts_dir, "carriers", "next-01", request.volume);
        auto st_zh = station_audio(audio_root, request, request.station);
        if (!prefix.empty() && !st_zh.empty()) {
            push_seg(core, std::move(prefix), short_gap_samples);
            push_seg(core, std::move(st_zh), short_gap_samples);
            push_english("en_next", request.station);
            assembled = true;
        } else {
            push_seg(core, load_part(parts_dir, "carriers", "generic-02", request.volume), short_gap_samples);
        }
    } else if (request.action == Action::approaching) {
        auto st_zh = station_audio(audio_root, request, request.station);
        auto mid = load_part(parts_dir, "carriers", "arriving-02", request.volume);
        auto care = load_part(parts_dir, "carriers", "arriving-03", request.volume);
        if (!st_zh.empty() && !mid.empty() && !care.empty()) {
            if (auto prefix = load_part(parts_dir, "carriers", "arriving-01", request.volume); !prefix.empty()) {
                push_seg(core, std::move(prefix), short_gap_samples);
            }
            push_seg(core, std::move(st_zh), short_gap_samples);
            push_seg(core, std::move(mid), short_gap_samples);
            push_seg(core, std::move(door_off), clause_gap_samples);
            push_seg(core, std::move(care), clause_gap_samples);
            push_english("en_arriving", request.station);
            assembled = true;
        } else {
            push_seg(core, load_part(parts_dir, "carriers", "generic-03", request.volume), short_gap_samples);
            push_seg(core, std::move(door_off), clause_gap_samples);
        }

        // 保留车外招揽上车播报：报本站与下车引导之后，播报可选进站安全前导、开往终点及可选“方向”与上车车门提示。
        auto term_zh = station_audio(audio_root, request, request.terminal_station);
        auto outer_to = load_part(parts_dir, "carriers", "outer-02", request.volume);
        auto outer_dir = load_part(parts_dir, "carriers", "outer-03", request.volume);
        auto outer_prefix = load_part(parts_dir, "carriers", "outer-01", request.volume);
        if (!route_segs.empty() && !term_zh.empty() && !outer_to.empty()) {
            const bool has_outer_prefix = !outer_prefix.empty();
            if (has_outer_prefix) {
                push_seg(core, std::move(outer_prefix), outer_gap_samples);
            }
            push_route(core, has_outer_prefix ? short_gap_samples : outer_gap_samples);
            push_seg(core, std::move(outer_to), short_gap_samples);
            push_seg(core, std::move(term_zh), short_gap_samples);
            if (!outer_dir.empty()) {
                push_seg(core, std::move(outer_dir), short_gap_samples);
            }
            push_seg(core, std::move(door_on), clause_gap_samples);
        } else if (!door_on.empty()) {
            if (!route_segs.empty()) {
                push_route(core, outer_gap_samples);
                push_seg(core, std::move(door_on), clause_gap_samples);
            } else {
                push_seg(core, std::move(door_on), outer_gap_samples);
            }
        }
    } else if (request.action == Action::finish) {
        const auto& term_id = !request.station.empty() ? request.station : request.terminal_station;
        auto st_zh = station_audio(audio_root, request, term_id);
        auto p1 = load_part(parts_dir, "carriers", "finish-01", request.volume);
        auto p2 = load_part(parts_dir, "carriers", "finish-02", request.volume);
        auto p3 = load_part(parts_dir, "carriers", "finish-03", request.volume);
        auto p4 = load_part(parts_dir, "carriers", "finish-04", request.volume);
        if (!st_zh.empty() && !p1.empty() && !p2.empty() && !p3.empty() && !p4.empty() && !route_segs.empty()) {
            push_seg(core, std::move(p1), short_gap_samples);
            push_seg(core, std::move(st_zh), short_gap_samples);
            push_seg(core, std::move(p2), short_gap_samples);
            push_seg(core, std::move(door_off), clause_gap_samples);
            push_seg(core, std::move(p3), clause_gap_samples);
            push_route(core, short_gap_samples);
            push_seg(core, std::move(p4), clause_gap_samples);
            assembled = true;
        } else {
            push_seg(core, load_part(parts_dir, "carriers", "generic-04", request.volume), short_gap_samples);
            push_seg(core, std::move(door_off), clause_gap_samples);
        }
    }

    // 发车事件（welcome / next）末尾附加轮播宣传语；超长时自动回退无宣传语版本，保证核心播报完整。
    if (!request.slogan_path.empty()
        && (request.action == Action::welcome || request.action == Action::next)) {
        if (auto slogan = wav(request.slogan_path, request.volume); !slogan.empty()) {
            auto with_slogan = core;
            with_slogan.push_back({std::move(slogan), clause_gap_samples});
            if (auto rendered = render_segments(with_slogan); !rendered.empty()) {
                return {std::move(rendered), assembled ? ClipKind::assembled : ClipKind::generic};
            }
        }
    }

    auto rendered = render_segments(core);
    if (rendered.empty()) {
        return {};
    }
    return {std::move(rendered), assembled ? ClipKind::assembled : ClipKind::generic};
}

} // namespace

Clip load_clip(const std::filesystem::path& directory, Action action,
               const std::string& station, int volume, bool terminal_before_arrival) {
    auto clip = load_family(directory, action, station, volume, terminal_before_arrival);
    if (clip.samples.empty() && action == Action::finish && terminal_before_arrival) {
        clip = load_family(directory, Action::approaching, station, volume, false);
        clip.terminal_fallback = !clip.samples.empty();
    }
    return clip;
}

Clip load_broadcast(const std::filesystem::path& audio_root, std::string_view language,
                    Action action, const std::string& station, int volume, bool terminal_before_arrival) {
    constexpr std::size_t language_gap = 9923; // 450 ms at 22,050 Hz.
    auto cue = wav(audio_root / "chime.wav", volume);
    Clip speech{cue, ClipKind::multilingual};
    const auto append = [&](Clip part, bool gap) {
        if (part.samples.empty()) {
            return false;
        }
        speech.terminal_fallback |= part.terminal_fallback;
        // 兼容旧整句覆盖文件开头可能自带的原始提示音。
        const auto begin = part.samples.size() > cue.size()
            && std::equal(cue.begin(), cue.end(), part.samples.begin())
            ? part.samples.begin() + cue.size() : part.samples.begin();
        if (gap) {
            speech.samples.resize(speech.samples.size() + language_gap, 0);
        }
        speech.samples.insert(speech.samples.end(), begin, part.samples.end());
        return true;
    };

    if (language != "all") {
        auto part = load_clip(audio_root / std::string(language), action, station, volume, terminal_before_arrival);
        speech.kind = part.kind;
        return append(std::move(part), false) ? std::move(speech) : Clip{};
    }
    bool gap = false;
    for (const auto* code : {"de", "en", "zh", "ja"}) {
        if (!append(load_clip(audio_root / code, action, station, volume, terminal_before_arrival), gap)) {
            return {};
        }
        gap = true;
    }
    return speech;
}

Clip load_broadcast(const std::filesystem::path& audio_root, const BroadcastRequest& request) {
    if (request.voice_pack == "xiaolijun" || request.voice_pack == "xiaoyuan") {
        if (auto preset = render_preset(audio_root, request)) return std::move(*preset);
        return load_beijing_broadcast(audio_root, request);
    }
    return load_broadcast(audio_root, request.language, request.action, request.station,
                          request.volume, request.terminal_before_arrival);
}

} // namespace coach
