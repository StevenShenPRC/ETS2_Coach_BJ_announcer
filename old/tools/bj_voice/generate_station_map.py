"""根据 station-map-ets2-1.62.tsv 与现有站名列表生成北京公交 1 对 1 站点映射表和 Colab 合成清单。"""

from __future__ import annotations

import csv
from pathlib import Path

from slice_parts import NATIVE_DOORS, NATIVE_ROUTE_TOKENS

ROOT = Path(__file__).resolve().parents[2]
LOCAL_APP = ROOT / "02-LocalAppData" / "CoachAnnouncer"
STATION_MAP_TSV = LOCAL_APP / "station-map-ets2-1.62.tsv"
ZH_STATIONS_DIR = LOCAL_APP / "audio" / "zh" / "stations"
OUT_MAPPING = Path(__file__).resolve().parent / "station_mapping_bj.tsv"
OUT_MANIFEST = Path(__file__).resolve().parent / "synthesis_manifest.tsv"
OUT_MANIFEST_XLJ = Path(__file__).resolve().parent / "synthesis_manifest_xiaolijun.tsv"
OUT_MANIFEST_XY = Path(__file__).resolve().parent / "synthesis_manifest_xiaoyuan.tsv"
OUT_VP_MANIFEST = Path(__file__).resolve().parent / "synthesis_manifest_viewpoints.tsv"

# 常见 ETS2 站点中文标准译名（不含后缀；脚本再按 line/tourist/viewpoint 1 对 1 拼接完整站点类型名称）
KNOWN_ZH_NAMES: dict[str, str] = {
    "a_coruna": "拉科鲁尼亚", "aalborg": "奥尔堡", "aarhus": "奥胡斯", "aberdeen": "阿伯丁",
    "ajaccio": "阿雅克肖", "akureyri": "阿克雷里", "albacete": "阿尔瓦塞特", "alban": "圣阿尔班",
    "alesund": "奥勒松", "algeciras": "阿尔赫西拉斯", "almaraz": "阿尔马拉兹", "almeria": "阿尔梅里亚",
    "alta": "阿尔塔", "amsterdam": "阿姆斯特丹", "ancona": "安科纳", "andenes": "安德内斯",
    "angers": "昂热", "ankara": "安卡拉", "antwerp": "安特卫普", "arad": "阿拉德",
    "argostoli": "阿尔戈斯托利", "artand": "阿坦德", "arvidsjaur": "阿尔维斯尧尔", "athens": "雅典",
    "bacau": "巴克乌", "badajoz": "巴达霍斯", "bailen": "拜伦", "baku": "巴库",
    "banja_luka": "巴尼亚卢卡", "banska_bystrica": "班斯卡-比斯特里察", "bar": "巴尔", "barcelona": "巴塞罗那",
    "bari": "巴里", "basel": "巴塞尔", "bastia": "巴斯蒂亚", "bayonne": "巴约讷",
    "beja": "贝雅", "belfast": "贝尔法斯特", "belgrade": "贝尔格莱德", "beograd": "贝尔格莱德",
    "bergen": "卑尔根", "berlin": "柏林", "bern": "伯尔尼", "bialystok": "比亚韦斯托克",
    "bihac": "比哈奇", "bijelo_polje": "比耶洛波列", "bilbao": "毕尔巴鄂", "birmingham": "伯明翰",
    "bitola": "比托拉", "blonduos": "布伦迪欧斯", "bodo": "博德", "bologna": "博洛尼亚",
    "bonifacio": "博尼法乔", "bordeaux": "波尔多", "borgarnes": "博尔加内斯", "borlange": "博伦厄",
    "bourges": "布尔日", "brasov": "布拉索夫", "bratislava": "布拉迪斯拉发", "bremen": "不来梅",
    "brest": "布雷斯特", "brighton": "布莱顿", "brno": "布尔诺", "brussel": "布鲁塞尔",
    "brussels": "布鲁塞尔", "bucharest": "布加勒斯特", "bucuresti": "布加勒斯特", "budapest": "布达佩斯",
    "burgas": "布尔加斯", "burgos": "布尔戈斯", "bydgoszcz": "比得哥什", "bystrica": "班斯卡-比斯特里察",
    "cagliari": "卡利亚里", "calais": "加来", "calarasi": "克勒拉希", "calvi": "卡尔维",
    "cambridge": "剑桥", "cardiff": "卡迪夫", "carlisle": "卡莱尔", "cassino": "卡西诺",
    "catania": "卡塔尼亚", "catanzaro": "卡坦扎罗", "cernavoda": "切尔纳沃德", "ceuta": "休达",
    "chania": "哈尼亚", "cherbourg": "瑟堡", "chios": "希俄斯", "ciudad_real": "雷阿尔城",
    "civaux": "西沃", "clermont": "克莱蒙费朗", "clermont_ferrand": "克莱蒙费朗", "cluj_napoca": "克卢日-纳波卡",
    "coimbra": "科英布拉", "cologne": "科隆", "constanta": "康斯坦察", "copenhagen": "哥本哈根",
    "cordoba": "科尔多瓦", "corfu": "科孚", "cork": "科克", "corticadas": "科蒂卡达斯",
    "craiova": "克拉约瓦", "daugavpils": "陶格夫匹尔斯", "debrecen": "德布勒森", "dijon": "第戎",
    "dombas": "东博斯", "dortmund": "多特蒙德", "dover": "多佛尔", "dresden": "德累斯顿",
    "dublin": "都柏林", "dubrovnik": "杜布罗夫尼克", "duisburg": "杜伊斯堡", "durres": "都拉斯",
    "dusseldorf": "杜塞尔多夫", "edinburgh": "爱丁堡", "edirne": "埃迪尔内", "egilsstadir": "埃伊尔斯塔济",
    "eindhoven": "埃因霍温", "el_ejido": "埃尔埃希多", "elblag": "埃尔布隆格", "erfurt": "埃尔福特",
    "esbjerg": "埃斯比约", "europoort": "欧洲港", "evora": "埃武拉", "exeter": "埃克塞特",
    "falun": "法伦", "faro": "法鲁", "felixstowe": "费利克斯托", "fier": "菲耶尔",
    "firenze": "佛罗伦萨", "florence": "佛罗伦萨", "frankfurt": "法兰克福", "frederikshv": "腓特烈港",
    "galati": "加拉茨", "galway": "戈尔韦", "gavle": "耶夫勒", "gdansk": "格但斯克",
    "gdynia": "格丁尼亚", "gdyne": "格丁尼亚", "gedser": "盖瑟", "geneva": "日内瓦",
    "geneve": "日内瓦", "genoa": "热那亚", "genova": "热那亚", "ghent": "根特",
    "gijon": "希洪", "giurgiu": "久尔久", "glasgow": "格拉斯哥", "golfech": "戈尔费什",
    "goteborg": "哥德堡", "gothenburg": "哥德堡", "granada": "格拉纳达", "graz": "格拉茨",
    "grimsby": "格里姆斯比", "groningen": "格罗宁根", "guarda": "瓜尔达", "gyor": "杰尔",
    "hamar": "哈马尔", "hamburg": "汉堡", "hamzabeyli": "哈姆扎贝利", "hannover": "汉诺威",
    "hanover": "汉诺威", "haparanda": "哈帕兰达", "harwich": "哈里奇", "helsingborg": "赫尔辛堡",
    "helsinki": "赫尔辛基", "heraklion": "伊拉克利翁", "hirtshals": "希茨海尔斯", "hofn": "赫本",
    "holmavik": "霍尔马维克", "honningsvag": "霍宁斯沃格", "huelva": "韦尔瓦", "hull": "赫尔",
    "hunedoara": "胡内多阿拉", "husavik": "胡萨维克", "iasi": "雅西", "ijmuiden": "艾默伊登",
    "innsbruck": "因斯布鲁克", "ioannina": "约阿尼纳", "isafjordur": "伊萨菲厄泽", "istanbul": "伊斯坦布尔",
    "ivalo": "伊瓦洛", "izmir": "伊兹密尔", "joensuu": "约恩苏", "jonkoping": "延雪平",
    "jyvaskyla": "于韦斯屈莱", "kajaani": "卡亚尼", "kalamata": "卡拉马塔", "kaliningrad": "加里宁格勒",
    "kalmar": "卡尔马", "kapellskar": "卡珀尔谢尔", "kapikule": "卡皮库勒", "karakaj": "卡拉凯",
    "karesuando": "卡雷苏安多", "karlovo": "卡尔洛沃", "karlskrona": "卡尔斯克鲁纳", "karlstad": "卡尔斯塔德",
    "kassel": "卡塞尔", "katowice": "卡托维兹", "kaunas": "考纳斯", "kavala": "卡瓦拉",
    "keflavik": "凯夫拉维克", "kiel": "基尔", "kirkenes": "希尔克内斯", "kiruna": "基律纳",
    "klagenfurt": "克拉根福", "klaipeda": "克莱佩达", "kobenhavn": "哥本哈根", "koblenz": "科布伦茨",
    "kokkola": "科科拉", "koln": "科隆", "koper": "科佩尔", "kosice": "科希策",
    "kotka": "科特卡", "kouvola": "科沃拉", "kozloduy": "科兹洛杜伊", "kragujevac": "克拉古耶瓦茨",
    "krakow": "克拉科夫", "kristiansand": "克里斯蒂安桑", "kristiansund": "克里斯蒂安松", "kunda": "昆达",
    "kuopio": "库奥皮奥", "kuusamo": "库萨莫", "la_rochelle": "拉罗谢尔", "lacq": "拉克",
    "lahti": "拉赫蒂", "lamia": "拉米亚", "lappeenranta": "拉彭兰塔", "larissa": "拉里萨",
    "larochelle": "拉罗谢尔", "laurent": "圣洛朗", "le_havre": "勒阿弗尔", "le_mans": "勒芒",
    "leeds": "利兹", "lehavre": "勒阿弗尔", "leipzig": "莱比锡", "lemans": "勒芒",
    "leon": "莱昂", "liege": "列日", "liepaja": "利耶帕亚", "lile_rousse": "利勒鲁斯",
    "lille": "里尔", "lillehammer": "利勒哈默尔", "limerick": "利默里克", "limoges": "利摩日",
    "linkoping": "林雪平", "linz": "林茨", "lisboa": "里斯本", "lisbon": "里斯本",
    "liverpool": "利物浦", "livorno": "利沃诺", "ljubljana": "卢布尔雅那", "lleida": "莱里达",
    "lodz": "罗兹", "london": "伦敦", "londonderry": "德里", "loviisa": "洛维萨",
    "lubeck": "吕贝克", "lublin": "卢布林", "luga": "卢加", "lulea": "吕勒奥",
    "luxembourg": "卢森堡", "lyon": "里昂", "madrid": "马德里", "magdeburg": "马格德堡",
    "malaga": "马拉加", "malmo": "马尔默", "manchester": "曼彻斯特", "mangalia": "曼加利亚",
    "mannheim": "曼海姆", "maribor": "马里博尔", "marseille": "马赛", "mazeikiai": "马热伊基艾",
    "mengibar": "门吉巴尔", "messina": "墨西拿", "metz": "梅斯", "mikkeli": "米凯利",
    "milan": "米兰", "milano": "米兰", "mitilini": "米蒂利尼", "mo_i_rana": "摩城",
    "montpellier": "蒙彼利埃", "mostar": "莫斯塔尔", "munchen": "慕尼黑", "munich": "慕尼黑",
    "murcia": "穆尔西亚", "mytilene": "米蒂利尼", "naantali": "楠塔利", "nadlac": "讷德拉克",
    "nantes": "南特", "naples": "那不勒斯", "napoli": "那不勒斯", "narva": "纳尔瓦",
    "narvik": "纳尔维克", "navia": "纳维亚", "newcastle": "纽卡斯尔", "nice": "尼斯",
    "niksic": "尼克希奇", "nis": "尼什", "nottingham": "诺丁汉", "novi_sad": "诺维萨德",
    "novo_mesto": "新梅斯托", "nuremberg": "纽伦堡", "nurnberg": "纽伦堡", "nynashamn": "尼奈斯港",
    "o_barco": "奥巴尔科", "odense": "欧登塞", "olafsvik": "奥拉夫斯维克", "olbia": "奥尔比亚",
    "olhao": "奥良", "olkiluoto": "奥尔基洛托", "olsztyn": "奥尔什丁", "oradea": "奥拉迪亚",
    "orebro": "厄勒布鲁", "ornskoldsvik": "恩舍尔兹维克", "osijek": "奥西耶克", "oslo": "奥斯陆",
    "osnabruck": "奥斯纳布吕克", "ostersund": "厄斯特松德", "ostrav": "俄斯特拉发", "ostrava": "俄斯特拉发",
    "oulu": "奥卢", "paldiski": "帕尔迪斯基", "palermo": "巴勒莫", "palma": "帕尔马",
    "paluel": "帕吕埃勒", "pamplona": "潘普洛纳", "panevezys": "帕内韦日斯", "paris": "巴黎",
    "parma": "帕尔马", "parnu": "派尔努", "patras": "帕特雷", "patreksfjord": "帕特雷克斯菲厄泽",
    "pec": "佩奇", "pecs": "佩奇", "pernik": "佩尔尼克", "perugia": "佩鲁贾",
    "pescara": "佩斯卡拉", "petersburg": "圣彼得堡", "piatra_neamt": "皮亚特拉-尼亚姆茨", "pirdop": "皮尔多普",
    "pitesti": "皮特什蒂", "pleven": "普列文", "plovdiv": "普罗夫迪夫", "plymouth": "普利茅斯",
    "plzen": "比尔森", "podgorica": "波德戈里察", "ponte_de_sor": "蓬蒂迪索尔", "pori": "波里",
    "port_sagunt": "萨贡托港", "porto": "波尔图", "portovecchio": "韦基奥港", "poznan": "波兹南",
    "prague": "布拉格", "pristina": "普里什蒂纳", "pskov": "普斯科夫", "puertollano": "普埃托利亚诺",
    "reggio_calabria": "雷焦卡拉布里亚", "reims": "兰斯", "rennes": "雷恩", "resita": "雷希察",
    "reykjavik": "雷克雅未克", "rezekne": "雷泽克内", "rhodes": "罗得岛", "riga": "里加",
    "rijeka": "里耶卡", "roma": "罗马", "rome": "罗马", "roscoff": "罗斯科夫",
    "rostock": "罗斯托克", "rotterdam": "鹿特丹", "rovaniemi": "罗瓦涅米", "ruse": "鲁塞",
    "salamanca": "萨拉曼卡", "salzburg": "萨尔茨堡", "sangiovanni": "圣乔瓦尼镇", "santander": "桑坦德",
    "sarajevo": "萨拉热窝", "sassari": "萨萨里", "selfoss": "塞尔福斯", "setubal": "塞图巴尔",
    "sevilla": "塞维利亚", "seville": "塞维利亚", "sheffield": "谢菲尔德", "siauliai": "希奥利艾",
    "sibiu": "锡比乌", "sines": "锡尼什", "skagen": "斯卡恩", "skelleftea": "谢莱夫特奥",
    "skopje": "斯科普里", "sodertalje": "南泰利耶", "sofia": "索非亚", "soria": "索里亚",
    "sosnovy_bor": "索斯诺维博尔", "southampton": "南安普顿", "split": "斯普利特", "stavanger": "斯塔万格",
    "steinkjer": "斯泰恩谢尔", "stettin": "什切青", "stockholm": "斯德哥尔摩", "strasbourg": "斯特拉斯堡",
    "stuttgart": "斯图加特", "sunderland": "桑德兰", "sundsvall": "松兹瓦尔", "suzzara": "苏扎拉",
    "svolvaer": "斯沃尔韦尔", "swansea": "斯旺西", "szeged": "塞格德", "szczecin": "什切青",
    "tallinn": "塔林", "tampere": "坦佩雷", "taranto": "塔兰托", "targu_mures": "特尔古穆列什",
    "tarragona": "塔拉戈纳", "tartu": "塔尔图", "tekirdag": "泰基尔达", "ternary": "特尔尼",
    "terni": "特尔尼", "teruel": "特鲁埃尔", "thessaloniki": "塞萨洛尼基", "thorshofn": "托尔斯港",
    "timisoara": "蒂米什瓦拉", "tirana": "地拉那", "torino": "都灵", "tornio": "托尔尼奥",
    "toulouse": "图卢兹", "tours": "图尔", "travemunde": "特拉弗明德", "trelleborg": "特雷勒堡",
    "trieste": "的里雅斯特", "trikala": "特里卡拉", "tromso": "特罗姆瑟", "trondheim": "特隆赫姆",
    "turin": "都灵", "turku": "图尔库", "tuzla": "图兹拉", "umea": "于默奥",
    "uppsala": "乌普萨拉", "utena": "乌田纳", "utrecht": "乌得勒支", "vaasa": "瓦萨",
    "valencia": "瓦伦西亚", "valga": "瓦尔加", "valladolid": "巴利亚多利德", "valmiera": "瓦尔米耶拉",
    "vandellos": "万德略斯", "varna": "瓦尔纳", "vasteraas": "韦斯特罗斯", "vasteras": "韦斯特罗斯",
    "vaxjo": "韦克舍", "veli_tarnovo": "大特尔诺沃", "veliko_tarnovo": "大特尔诺沃", "venezia": "威尼斯",
    "venice": "威尼斯", "ventspils": "文茨皮尔斯", "verona": "维罗纳", "vienna": "维也纳",
    "vigo": "维戈", "viitasaari": "维塔萨里", "villach": "菲拉赫", "villarreal": "比利亚雷亚尔",
    "vilnius": "维尔纽斯", "vlore": "发罗拉", "vologda": "沃洛格达", "vyborg": "维堡",
    "warsaw": "华沙", "warszawa": "华沙", "werlte": "韦尔特", "wien": "维也纳",
    "winsen": "温森", "wroclaw": "弗罗茨瓦夫", "zadar": "扎达尔", "zagreb": "萨格勒布",
    "zaragoza": "萨拉戈萨", "zenica": "泽尼察", "zurich": "苏黎世", "zvolen": "兹沃伦",
}

ZH_SUFFIX = {
    "line": "公交场站",
    "tourist": "景区",
    "viewpoint": "观景台",
}

EN_SUFFIX = {
    "line": "Bus Terminal",
    "tourist": "Scenic Area",
    "viewpoint": "Viewpoint",
}


def pretty_en(station_id: str) -> str:
    stem = station_id
    for prefix in ("album.viewpoints.", "album.viewpoint.", "viewpoints.", "city."):
        if stem.startswith(prefix):
            stem = stem[len(prefix):]
    parts = [p.capitalize() for p in stem.replace(".", "_").split("_") if p]
    return " ".join(parts)


def lookup_base_zh(station_id: str) -> tuple[str, bool]:
    # 精确匹配与去前缀/后缀匹配
    candidates = [station_id]
    for prefix in ("album.viewpoints.", "album.viewpoint.", "viewpoints.", "city."):
        if station_id.startswith(prefix):
            candidates.append(station_id[len(prefix):])
    expanded = []
    for c in candidates:
        expanded.append(c)
        if "_" in c:
            expanded.append(c.split("_", 1)[0])
        if "-" in c:
            expanded.append(c.split("-", 1)[0])
    for key in expanded:
        if key in KNOWN_ZH_NAMES:
            return KNOWN_ZH_NAMES[key], False
    return pretty_en(station_id), True


def main() -> None:
    stations: dict[str, str] = {}
    if STATION_MAP_TSV.is_file():
        for raw in STATION_MAP_TSV.read_text(encoding="utf-8").splitlines():
            line = raw.strip()
            if not line or line.startswith("#"):
                continue
            parts = line.split("\t")
            if len(parts) >= 2:
                stop_class, sid = parts[0].strip(), parts[1].strip()
                if sid and sid not in stations:
                    stations[sid] = stop_class if stop_class in ZH_SUFFIX else "line"

    if ZH_STATIONS_DIR.is_dir():
        for wav in sorted(ZH_STATIONS_DIR.glob("*.wav")):
            if wav.stem not in stations:
                stations[wav.stem] = "line"

    mapping_rows = []
    manifest_rows = []
    vp_manifest_rows = []

    for sid in sorted(stations):
        stop_class = stations[sid]
        base_zh, needs_review = lookup_base_zh(sid)
        bj_zh_full = f"{base_zh}{ZH_SUFFIX[stop_class]}"
        en_base = pretty_en(sid)
        en_full = f"{en_base} {EN_SUFFIX[stop_class]}"
        mapping_rows.append([sid, stop_class, base_zh, bj_zh_full, en_full, "1" if needs_review else "0"])
        if stop_class == "viewpoint":
            runtime_id = sid if sid.startswith("album.") else f"album.viewpoints.{sid}"
            vp_manifest_rows.append(["viewpoint_zh", f"stations_zh/{runtime_id}.wav", "ZH", bj_zh_full])
        else:
            manifest_rows.append(["station_zh", f"stations_zh/{sid}.wav", "ZH", bj_zh_full])

    # 全部 carriers 与全部 10 个原生 doors 已改由 slice_parts.py 直接从原音频无损裁切拼接；
    # 仅物理缺字的 doors（小媛 door_on_3 / door_on_4）及各音色缺失的 route_tokens 写入对应音色 Colab 清单。
    doors_meta = [
        ("door_off_2", "请您从后门下车。"),
        ("door_on_2", "请您从前门上车。"),
        ("door_off_3", "请您从前后门下车。"),
        ("door_on_3", "请您从中门上车。"),
        ("door_off_4", "请您从一四门下车。"),
        ("door_on_4", "请您从二三门上车。"),
    ]

    # 自定义线路号词元（route_tokens）；default_coach 已全量改用原音“无人售票车”
    route_tokens = [
        ("kuai_su_zhi_da_zhuan_xian", "快速直达专线"),
        ("kuai_su_gong_jiao", "快速公交"),
        ("ye_ban", "夜班"),
        ("kuai_che", "快车"),
        ("qu_jian", "区间"),
        ("zhuan_xian", "专线"),
        ("gong_jiao", "公交"),
        ("brt", "快速公交"),
        ("zhuan", "专"), ("ye", "夜"), ("kuai", "快"), ("te", "特"),
        ("lu", "路"), ("xian", "线"), ("hao", "号"),
        ("tong", "通"), ("xing", "兴"), ("chang", "昌"), ("shun", "顺"),
        ("mi", "密"), ("huai", "怀"), ("ping", "平"), ("yan", "延"),
        ("fang", "房"), ("men", "门"), ("dong", "东"), ("xi", "西"),
        ("nan", "南"), ("bei", "北"), ("nei", "内"), ("wai", "外"),
        ("huan", "环"), ("lin", "临"), ("wei", "微"), ("da", "大"),
        ("gao", "高"), ("yi", "亦"), ("fu", "副"), ("zhi", "支"),
        ("bai", "摆"), ("du", "渡"),
        ("d0", "零"), ("d1", "一"), ("d2", "二"), ("d3", "三"), ("d4", "四"),
        ("d5", "五"), ("d6", "六"), ("d7", "七"), ("d8", "八"), ("d9", "九"),
    ]

    def build_pack_rows(pack: str) -> list[list[str]]:
        rows = list(manifest_rows)
        native_doors = NATIVE_DOORS[pack]
        native_tokens = NATIVE_ROUTE_TOKENS[pack]
        for stem, text in doors_meta:
            if stem not in native_doors:
                rows.append(["door", f"parts/doors/{stem}.wav", "ZH", text])
        for stem, text in route_tokens:
            if stem not in native_tokens:
                rows.append(["route_token", f"parts/route_tokens/{stem}.wav", "ZH", text])
        return rows

    rows_xlj = build_pack_rows("xiaolijun")
    rows_xy = build_pack_rows("xiaoyuan")

    with OUT_MAPPING.open("w", encoding="utf-8", newline="") as f:
        w = csv.writer(f, delimiter="\t", lineterminator="\n")
        w.writerow(["station_id", "stop_class", "base_zh", "bj_zh_full", "en_name", "needs_review"])
        w.writerows(mapping_rows)

    for out_path, rows_data in (
        (OUT_MANIFEST, manifest_rows),
        (OUT_MANIFEST_XLJ, rows_xlj),
        (OUT_MANIFEST_XY, rows_xy),
    ):
        with out_path.open("w", encoding="utf-8", newline="") as f:
            w = csv.writer(f, delimiter="\t", lineterminator="\n")
            w.writerow(["category", "rel_path", "language", "text"])
            w.writerows(rows_data)

    with OUT_VP_MANIFEST.open("w", encoding="utf-8", newline="") as f:
        w = csv.writer(f, delimiter="\t", lineterminator="\n")
        w.writerow(["category", "rel_path", "language", "text"])
        w.writerows(vp_manifest_rows)

    city_rows = [r for r in mapping_rows if r[1] != "viewpoint"]
    city_reviewed = sum(1 for r in city_rows if r[-1] == "0")
    print(f"已生成 1对1 站点映射 {len(mapping_rows)} 条（真实城市 {len(city_rows)} 条已全部命中中文 {city_reviewed}/{len(city_rows)}，观景台 {len(mapping_rows) - len(city_rows)} 条已独立分离）-> {OUT_MAPPING}")
    print(f"已生成纯中文站名合成清单 {len(manifest_rows)} 条 -> {OUT_MANIFEST}")
    print(f"已生成肖丽君专属 Colab 清单 {len(rows_xlj)} 条（站名 {len(manifest_rows)} + 缺字词元 {len(rows_xlj) - len(manifest_rows)}）-> {OUT_MANIFEST_XLJ}")
    print(f"已生成小媛专属 Colab 清单 {len(rows_xy)} 条（站名 {len(manifest_rows)} + 缺字门词/词元 {len(rows_xy) - len(manifest_rows)}）-> {OUT_MANIFEST_XY}")
    print(f"已生成可选观景台扩展清单 {len(vp_manifest_rows)} 条 -> {OUT_VP_MANIFEST}")


if __name__ == "__main__":
    main()
