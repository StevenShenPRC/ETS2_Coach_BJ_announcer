auto ticket_audio(const std::filesystem::path& root, const BroadcastRequest& r) {
    const auto tokens = tokenize_route(r.route_number);
    if (tokens) for (const auto& token : *tokens)
        if (token.size() == 4 && token.starts_with("brt")) return std::vector<std::int16_t>{};
    const bool semi = r.ticket_mode == "semi" || (r.ticket_mode == "auto" && (r.doors == 3 || r.doors == 4));
    const auto file = semi ? "parts/tickets/semi.wav" : "parts/tickets/normal.wav";
    auto pcm = wav(root / r.voice_pack / file, r.volume);
    if (pcm.empty()) pcm = wav(root / "xiaolijun" / file, r.volume);
    return pcm;
}

auto station_audio(const std::filesystem::path& root, const BroadcastRequest& r, const std::string& name) {
    const bool viewpoint = name.starts_with("album.viewpoints.") || (!name.empty() && name == r.viewpoint_id);
    const bool enabled = viewpoint ? r.suffix_viewpoint : r.tourist_job ? r.suffix_tourist : r.suffix_line;
    const auto suffix = viewpoint ? "viewpoint" : r.tourist_job ? "tourist" : "line";
    for (auto voice : {r.voice_pack, std::string_view("xiaolijun"), std::string_view("xiaoyuan")}) {
        auto base = load_station_wav(root / voice, "stations_base", name, r.volume);
        if (base.empty() && viewpoint && !name.starts_with("album.viewpoints."))
            base = load_station_wav(root / voice, "stations_base", "album.viewpoints." + name, r.volume);
        if (base.empty()) continue;
        if (enabled) {
            auto tail = load_part(root / voice / "parts", "suffix", suffix, r.volume);
            base.insert(base.end(), tail.begin(), tail.end());
        }
        return base;
    }
    // Legacy recordings already include a suffix.
    auto old = load_station_wav(root / r.voice_pack, "stations_zh", name, r.volume);
    if (old.empty()) old = load_station_wav(root / "xiaolijun", "stations_zh", name, r.volume);
    return old;
}

// Included after the WAV helpers, inside the private namespace.
// A missing or invalid scene falls back to the built-in announcement.
std::optional<Clip> render_preset(const std::filesystem::path& root, const BroadcastRequest& r) {
    std::ifstream file;
    std::istringstream memory;
    if (r.preset && !r.preset->empty()) {
        if (r.preset->size() > 262144) return {};
        memory.str(std::string(*r.preset));
    } else {
        if (!r.preset) file.open(root / "active.bjp", std::ios::binary);
        if (!file.is_open()) file.open(root / "default.bjp", std::ios::binary);
        if (!file || file.seekg(0, std::ios::end).tellg() > 262144) return {};
        file.seekg(0);
    }
    std::istream& input = file.is_open() ? static_cast<std::istream&>(file) : static_cast<std::istream&>(memory);
    std::string line;
    if (!std::getline(input, line) || trim_spaces(line) != "BJ-1") return {};
    const auto key = std::string(action_names[static_cast<size_t>(r.action)]) + "=";
    while (std::getline(input, line)) {
        if (!line.starts_with(key)) continue;
        const bool explicit_ticket = line.find(":@ticket") != std::string::npos;
        std::istringstream tokens(line.substr(key.size()));
        std::vector<Segment> segments;
        size_t duration = 0;
        const auto append = [&](std::vector<std::int16_t> samples, size_t gap) {
            if (samples.empty()) return false;
            duration += samples.size() + (segments.empty() ? 0 : gap);
            if (duration > max_announcement_samples) return false;
            segments.push_back({std::move(samples), gap});
            return true;
        };
        std::string token;
        const auto voice = root / std::string(r.voice_pack);
        while (tokens >> token) {
            const auto colon = token.find(':');
            if (colon == std::string::npos) return {};
            unsigned ms{};
            const auto result = std::from_chars(token.data(), token.data()+colon, ms);
            if (result.ec != std::errc{} || result.ptr != token.data()+colon || ms > 60000) return {};
            size_t gap = ms * 22050 / 1000;
            auto id = token.substr(colon+1);
            std::vector<std::int16_t> pcm;
            if (id == "@from") {
                if (r.origin_station.empty() || !station_id_valid(r.origin_station)) continue;
                pcm = wav(voice / "parts/carriers/welcome-04.wav", r.volume);
                if (pcm.empty()) pcm = wav(root / "xiaolijun/parts/carriers/welcome-04.wav", r.volume);
            } else if (id == "@lastflag") {
                if (!r.last_leg) continue;
                pcm = wav(voice / "parts/carriers/next-02.wav", r.volume);
                if (pcm.empty()) pcm = wav(root / "xiaolijun/parts/carriers/next-02.wav", r.volume);
            } else if (id == "@route") {
                auto route = load_route_segments(voice / "parts", r.route_number, r.volume, false);
                if (route.empty()) route = load_route_segments(root / "xiaoyuan/parts", r.route_number, r.volume, false);
                if (route.empty()) {
                    if (explicit_ticket) continue;
                    auto ticket = ticket_audio(root, r);
                    if (!ticket.empty()) route.push_back(std::move(ticket));
                    else route = load_route_segments(voice / "parts", r.route_number, r.volume);
                    if (route.empty()) route = load_route_segments(root / "xiaoyuan/parts", r.route_number, r.volume);
                    if (route.empty()) return {};
                }
                for (auto& part : route) {
                    if (!append(std::move(part), gap)) return {};
                    gap = short_gap_samples;
                }
                continue;
            } else if (id == "@slogan") {
                if (r.slogan_path.empty()) continue;
                pcm = wav(r.slogan_path, r.volume);
            } else if (id == "@ticket") {
                pcm = ticket_audio(root, r);
                if (pcm.empty()) continue;
            } else if (id == "@off" || id == "@on") {
                pcm = load_door_audio(voice / "parts", r.doors, id == "@on", r.volume);
            } else if (id == "@origin" || id == "@next" || id == "@station" || id == "@terminal") {
                const auto& name = id == "@origin" ? r.origin_station :
                                   id == "@next" ? r.next_station :
                                   id == "@terminal" && r.action != Action::finish ? r.terminal_station : r.station;
                if (name.empty()) continue;
                pcm = station_audio(root, r, name);
            } else {
                if (id.starts_with("@voice/")) id.replace(0,6,r.voice_pack);
                if (id.empty() || id.front() == '/' || id.find("//") != std::string::npos ||
                    id.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-/") != std::string::npos)
                    return {};
                pcm = wav(root / (id + ".wav"), r.volume);
                if (pcm.empty() && id == "xiaoyuan/parts/carriers/finish-05")
                    pcm = wav(root / "xiaolijun/parts/carriers/finish-05.wav", r.volume);
            }
            if (!append(std::move(pcm), gap)) return {};
        }
        if (segments.empty()) return Clip{{}, ClipKind::assembled, false, true};
        return Clip{render_segments(segments), ClipKind::assembled, false};
    }
    return {};
}
