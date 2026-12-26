#include "audio_clip.hpp"
#include "voices.hpp"

#include <algorithm>
#include <fstream>
#include <cstdio>
#include <stdexcept>
#include <string_view>

using coach::Action;
using coach::ClipKind;

void check(bool good, const char* message) {
    if (!good) {
        std::fprintf(stderr, "%s\n", message);
        throw std::runtime_error(message);
    }
}

int main(int argc, char** argv) {
    if (argc == 6 && std::string_view(argv[1]) == "render") {
        const auto action = static_cast<Action>(std::stoi(argv[3]));
        const auto clip = coach::load_broadcast(argv[2], "all", action, argv[4], 100);
        check(clip.kind == ClipKind::multilingual, "example must use all four languages");
        std::ofstream out(argv[5], std::ios::binary);
        out.write(reinterpret_cast<const char*>(clip.samples.data()),
                  static_cast<std::streamsize>(clip.samples.size() * sizeof(std::int16_t)));
        return out ? 0 : 1;
    }
    if (argc == 4 && std::string_view(argv[1]) == "packs") {
        coach::BroadcastRequest request{};
        request.station = request.next_station = "dover";
        request.origin_station = "tallinn";
        request.terminal_station = "helsinki";
        request.volume = 65;
        for (auto id : {"xiaolijun", "xiaoyuan", "xiaolijun"}) {
            check(coach::voices::select(argv[3], id), "archive rejected");
            request.voice_pack = id;
            for (auto action : {Action::welcome, Action::next, Action::approaching, Action::finish}) {
                request.action = action;
                auto expected = coach::load_broadcast(argv[2], request);
                auto packed = coach::load_broadcast(argv[3], request);
                check(!packed.samples.empty() && packed.samples == expected.samples, "pack PCM mismatch");
            }
        }
        auto before = coach::load_broadcast(argv[3], request);
        check(!coach::voices::select(argv[3], "broken"), "invalid pack accepted");
        check(coach::load_broadcast(argv[3], request).samples == before.samples,
              "failed switch lost the active pack");
        return 0;
    }
    check(argc == 3, "expected fixture and asset directories");
    const std::filesystem::path fixture(argv[1]);
    auto get = [&](Action action, const char* stop) {
        return coach::load_clip(fixture, action, stop, 50);
    };
    const auto example = get(Action::welcome, "sample");
    check(example.kind == ClipKind::assembled, "welcome should assemble");
    check(example.samples.size() == 4414, "two 100ms gaps");
    check(example.samples[0] == 500 && example.samples[2206] == 1000
          && example.samples.back() == 1500, "prefix, name and suffix order and gain");
    check(get(Action::next, "sample").samples.size() == 2208, "next needs no suffix");
    check(get(Action::welcome, "missing").kind == ClipKind::generic, "unknown station fallback");
    check(get(Action::welcome, "custom").kind == ClipKind::named, "preserve whole-WAV override");
    check(get(Action::finish, "sample").kind == ClipKind::generic, "missing tail fallback");
    const auto before_terminal = coach::load_clip(fixture, Action::finish, "sample", 50, true);
    check(before_terminal.kind == ClipKind::assembled && before_terminal.samples.front() == 600
        && before_terminal.samples.back() == 1600, "terminal soon uses distinct pre-arrival audio");
    const auto generic_terminal = coach::load_clip(fixture, Action::finish, "unknown", 50, true);
    check(generic_terminal.kind == ClipKind::generic && generic_terminal.samples.front() == 1800,
          "unknown station still receives pre-arrival language");
    check(get(Action::welcome, "long").kind == ClipKind::generic, "oversized assembly fallback");
    check(get(Action::welcome, "broken").kind == ClipKind::generic, "corrupt station fallback");

    const auto repeated = get(Action::approaching, "sample");
    check(repeated.kind == ClipKind::assembled && repeated.samples.size() == 8825
          && repeated.samples[0] == 500 && repeated.samples[2206] == 1000
          && repeated.samples[4412] == 1500 && repeated.samples[6618] == 1000
          && repeated.samples.back() == 2000, "one stored station clip can play twice");

    const auto all = coach::load_broadcast(fixture, "all", Action::next, "unknown", 50);
    check(all.kind == ClipKind::multilingual, "load four languages");
    check(all.samples.size() == 29774, "chime, four clips, and three language gaps");
    check(all.samples[0] == 500 && all.samples[1] == 1000 && all.samples[9925] == 1500
          && all.samples[19849] == 2000 && all.samples.back() == 2500,
          "one chime and correct language order, including a legacy cue");
    check(coach::load_broadcast(fixture, "all", Action::welcome, "missing", 50).samples.empty(),
          "never emit an incomplete four-language sequence");
    const auto mixed = coach::load_broadcast(fixture, "all", Action::finish, "sample", 50, true);
    check(mixed.kind == ClipKind::multilingual && mixed.terminal_fallback && mixed.samples.back() == 3000,
          "if a language lacks the terminal preview use its approaching audio");
    const std::filesystem::path assets(argv[2]);
    // 北京公交语音包拼接、门数切换、自定义线路号、车外招揽与宣传语溢出口径验证
    {
        coach::BroadcastRequest req;
        req.voice_pack = "xiaolijun";
        req.action = Action::welcome;
        req.station = "prague";
        req.next_station = "berlin";
        req.terminal_station = "prague";
        req.route_number = "专73路";
        req.doors = 3;
        req.slogan_path = fixture / "xiaolijun/parts/slogans/01.wav";
        req.volume = 100;
        const auto bj_welcome = coach::load_broadcast(fixture, req);
        check(bj_welcome.kind == ClipKind::assembled && !bj_welcome.samples.empty(), "BJ welcome assemble failed");
        check(bj_welcome.samples.front() == 700, "BJ pack should use pack-specific chime.wav");
        check(bj_welcome.samples.back() == 5001, "BJ welcome should append trailing slogan");

        // 若宣传语会突破 60 秒上限，自动剥离宣传语以保证核心报站完整
        req.slogan_path = fixture / "xiaolijun/parts/slogans/02.wav";
        const auto bj_no_overflow = coach::load_broadcast(fixture, req);
        check(bj_no_overflow.kind == ClipKind::assembled && bj_no_overflow.samples.back() != 5002,
              "oversized slogan must be omitted safely");

        // 到站播报应含对应门数的下车词及车外招揽上车词
        req.action = Action::approaching;
        req.station = "berlin";
        req.doors = 4;
        req.slogan_path.clear();
        const auto bj_approach = coach::load_broadcast(fixture, req);
        check(bj_approach.kind == ClipKind::assembled && !bj_approach.samples.empty(), "BJ approaching failed");
        check(bj_approach.samples.back() == 3104, "BJ outer speaker must end with 4-door boarding instruction");
        check(std::ranges::find(bj_approach.samples, 3004) != bj_approach.samples.end(),
              "BJ arriving must include 4-door alighting instruction");
        check(std::ranges::find(bj_approach.samples, 4070) != bj_approach.samples.end(),
              "BJ outer speaker must include tokenized route prefix");

        // 空线路号回退 default_coach（本次客车）
        req.route_number.clear();
        req.doors = 2;
        const auto bj_default_route = coach::load_broadcast(fixture, req);
        check(bj_default_route.samples.back() == 3102, "2-door boarding instruction missing");
        check(std::ranges::find(bj_default_route.samples, 4000) != bj_default_route.samples.end(),
              "blank route number must fall back to default_coach");
    }
    // 纯中文语音包（xiaoyuan，无 stations_en 与英文母句）在全部 4 类播报动作下均可完整组装
    {
        coach::BroadcastRequest xy_req;
        xy_req.voice_pack = "xiaoyuan";
        xy_req.station = "prague";
        xy_req.next_station = "berlin";
        xy_req.terminal_station = "prague";
        xy_req.route_number.clear();
        xy_req.doors = 2;
        xy_req.slogan_path = fixture / "xiaoyuan/parts/slogans/01.wav";
        xy_req.volume = 100;

        xy_req.action = Action::welcome;
        const auto xy_welcome = coach::load_broadcast(fixture, xy_req);
        check(xy_welcome.kind == ClipKind::assembled && xy_welcome.samples.front() == 710
                  && xy_welcome.samples.back() == 5011,
              "pure-ZH welcome must assemble with chime and trailing slogan");

        xy_req.action = Action::next;
        const auto xy_next = coach::load_broadcast(fixture, xy_req);
        check(xy_next.kind == ClipKind::assembled && xy_next.samples.back() == 5011,
              "pure-ZH next must assemble without English audio");

        xy_req.action = Action::approaching;
        xy_req.doors = 3;
        xy_req.slogan_path.clear();
        const auto xy_approach = coach::load_broadcast(fixture, xy_req);
        check(xy_approach.kind == ClipKind::assembled && xy_approach.samples.back() == 3113
                  && std::ranges::find(xy_approach.samples, 1490) != xy_approach.samples.end()
                  && std::ranges::find(xy_approach.samples, 1690) != xy_approach.samples.end()
                  && std::ranges::find(xy_approach.samples, 1710) != xy_approach.samples.end()
                  && std::ranges::find(xy_approach.samples, 2310) != xy_approach.samples.end()
                  && std::ranges::find(xy_approach.samples, 4001) != xy_approach.samples.end()
                  && std::ranges::find(xy_approach.samples, 3013) != xy_approach.samples.end(),
              "pure-ZH approaching without outer_dir must still assemble full outer broadcast");

        xy_req.action = Action::finish;
        xy_req.doors = 4;
        const auto xy_finish = coach::load_broadcast(fixture, xy_req);
        check(xy_finish.kind == ClipKind::assembled
                  && std::ranges::find(xy_finish.samples, 3014) != xy_finish.samples.end(),
              "pure-ZH finish must include 4-door alighting prompt");
    }
    coach::BroadcastRequest real{};
    real.action = Action::next;
    real.station = "dover";
    real.next_station = "dover";
    real.voice_pack = "xiaolijun";
    real.volume = 65;
    const auto clip = coach::load_broadcast(assets, real);
    check(clip.kind == ClipKind::assembled && !clip.samples.empty(), "packaged Beijing station");

    real.origin_station = "tallinn";
    real.terminal_station = "helsinki";
    real.next_station = "dover";
    for (auto voice : {"xiaolijun", "xiaoyuan"}) {
        real.voice_pack = voice;
        for (auto scene : {Action::welcome, Action::next, Action::approaching, Action::finish}) {
            real.action = scene;
            auto result = coach::load_broadcast(assets, real);
            check(result.kind == ClipKind::assembled && result.samples.size() > 22050 * 4,
                  "default scene missing or incomplete");
        }
    }
    real.action = Action::next;
    real.voice_pack = "xiaolijun";
    const auto normal = coach::load_broadcast(assets, real);
    real.last_leg = true;
    const auto last = coach::load_broadcast(assets, real);
    check(last.samples.size() > normal.samples.size() + 16000, "last-leg prompt missing");
    real.origin_station.clear();
    auto active = fixture / "active.bjp";
    std::ofstream(active) << "BJ-1\nnext=0:@route\n";
    auto from_json = real;
    from_json.route_number = "300路";
    from_json.preset = "BJ-1\nwelcome=\nnext=\napproaching=\nfinish=\n";
    check(coach::load_broadcast(fixture, from_json).muted, "JSON scene must override active.bjp");
    from_json.preset = "";
    check(coach::load_broadcast(assets, from_json).samples.size() > 22050 * 4, "empty preset uses bundled audio");
    const auto route_samples = [&](const char* number) {
        auto req = real;
        req.volume = 100;
        req.route_number = number;
        auto samples = coach::load_broadcast(fixture, req).samples;
        std::erase(samples, 0);
        return samples;
    };
    using Pcm = std::vector<std::int16_t>;
    check(route_samples("工人先锋号线路300路") == Pcm{6601,6300}, "worker_bj");
    check(route_samples("青年文明号线路300路") == Pcm{6602,6300}, "youth_bj");
    check(route_samples("全国青年文明号线路300路") == Pcm{6603,6300}, "youth_cn");
    check(route_samples("敬老爱老示范线路300路") == Pcm{6604,6300}, "senior_bj");
    check(route_samples("全国敬老文明号线路300路") == Pcm{6605,6300}, "senior_cn");
    check(route_samples("全国工人先锋号线路 300路外环") == Pcm{6600,6300,4102,4103}, "honor and loop");
    std::ofstream(active) << "BJ-1\nnext=0:@route 0:@ticket\n";
    check(route_samples("全国工人先锋号线路快速公交1线车") == Pcm{6600,6701}, "honored BRT skips ticket");
    check(route_samples("BRT2") == Pcm{6702} && route_samples("快速公交３线") == Pcm{6703}
          && route_samples("brt4") == Pcm{6704}, "BRT variants");

    std::ofstream(active) << "BJ-1\nnext=0:@route\n";
    check(route_samples("专73路") == Pcm{4070,6073}, "whole number between route words");
    check(route_samples("专７3路") == Pcm{4070,6073}, "mixed width digits");
    check(route_samples("专73") == Pcm{4070,6073}, "recorded suffix for bare number");
    check(route_samples("专73路区间") == Pcm{4070,6073,4090}, "keep text after suffix");
    check(route_samples("73区间") == Pcm{4007,4003,4090}, "no extra suffix inside a route");
    check(route_samples("37路") == Pcm{4003,4007,4080}, "fallback retains suffix");
    check(route_samples("300") == Pcm{6300} && route_samples("300路") == Pcm{6300}, "no implicit direction");
    check(route_samples("300路内环") == Pcm{6300,4101,4103}, "inner loop suffix");
    check(route_samples("300路外环") == Pcm{6300,4102,4103}, "outer loop suffix");
    check(route_samples("300内环") == Pcm{6300,4101,4103}, "implicit lu before loop suffix");
    check(route_samples("73") == Pcm{5073}, "custom recording takes priority");
    check(route_samples("1") == Pcm{6001} && route_samples("999") == Pcm{6999}, "number bounds");
    check(route_samples("37") == Pcm{4003,4007,4080}, "missing number retains implicit lu");
    check(route_samples("37内环") == Pcm{4003,4007,4080,4101,4103}, "fallback before loop suffix");
    check(route_samples("073") == Pcm{4010,4007,4003}, "leading zero");
    check(route_samples("7373") == Pcm{4007,4003,4007,4003}, "four digits");
    check(route_samples("7-3") == Pcm{4007,4003}, "separator breaks number");
    auto copy_sample = [&](const char* dst, const char* src) {
        auto file = fixture / "xiaolijun" / dst;
        std::filesystem::create_directories(file.parent_path());
        std::filesystem::copy_file(assets / "xiaolijun" / src, file, std::filesystem::copy_options::overwrite_existing);
    };
    copy_sample("parts/tickets/normal.wav","parts/tickets/normal.wav");
    copy_sample("parts/tickets/semi.wav","parts/tickets/semi.wav");
    std::ofstream(active) << "BJ-1\nnext=0:@route 0:@ticket\n";
    check(route_samples("1路").size() > 1, "ordinary route keeps ticket");
    check(route_samples("BRT1") == Pcm{6701}, "BRT suppresses normal");
    const auto two = coach::load_broadcast(fixture,real).samples;
    real.doors = 3;
    check(route_samples("快速公交1线车") == Pcm{6701}, "BRT suppresses semi");
    const auto three = coach::load_broadcast(fixture,real).samples;
    check(!two.empty() && !three.empty() && two != three, "automatic ticket");
    real.doors = 4;
    check(coach::load_broadcast(fixture,real).samples == three, "four doors");
    real.ticket_mode = "normal";
    check(coach::load_broadcast(fixture,real).samples == two, "ticket override");
    std::ofstream(active) << "BJ-1\nnext=0:@ticket\n";
    check(coach::load_broadcast(fixture,real).samples == two, "no duplicate ticket");
    copy_sample("stations_base/dover.wav","parts/tickets/normal.wav");
    copy_sample("parts/suffix/line.wav","parts/tickets/normal.wav");
    copy_sample("parts/suffix/tourist.wav","parts/tickets/semi.wav");
    std::ofstream(active) << "BJ-1\nnext=0:@next\n";
    check(coach::load_broadcast(fixture,real).samples==two, "suffix off by default");
    real.suffix_line=true;
    check(coach::load_broadcast(fixture,real).samples.size()==2*two.size(), "line suffix");
    real.suffix_line=false;
    check(coach::load_broadcast(fixture,real).samples==two, "suffix off");
    real.tourist_job=true;
    real.suffix_tourist=true;
    check(coach::load_broadcast(fixture,real).samples.size()==two.size()+three.size(), "tourist suffix");
    std::ofstream(active) << "BJ-1\nnext=0:@voice/parts/carriers/next-01 500:@voice/parts/carriers/next-01\n";
    auto repeat = coach::load_broadcast(fixture,real);
    check(repeat.samples.size() > 11025 && repeat.samples.front() == repeat.samples.back(),
          "saved sequence must allow repeats and pauses");
    std::ofstream(active) << "BJ-1\nnext=0:../outside\n";
    auto invalid = coach::load_broadcast(fixture,real);
    std::ofstream(active) << "BJ-1\nnext=\n";
    check(coach::load_broadcast(fixture,real).muted, "empty scene should be silent");
    std::ofstream(active) << "BJ-1\nnext=0:@origin 70:@origin\n";
    check(coach::load_broadcast(fixture,real).muted, "no first stop must not use another station");
    check(invalid.samples.size() != repeat.samples.size(), "reject invalid paths");
}
