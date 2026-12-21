"""Generate one shared supplemental manifest for both voice packs."""
from pathlib import Path

def number_text(n):
    """Beijing bus convention. The suffix belongs to the recording."""
    if not 1 <= n <= 999:
        raise ValueError(n)
    digits = '零一二三四五六七八九'
    if n < 10:
        text = digits[n]
    elif n < 100:
        tens, units = divmod(n, 10)
        text = (digits[tens] if tens > 1 else '') + '十' + (digits[units] if units else '')
    elif n % 100 == 0:
        text = digits[n // 100] + '百'
    else:
        text = ''.join('零幺二三四五六七八九'[int(c)] for c in str(n))
    return text + '路'

HONORS = {'worker_cn': '全国工人先锋号线路', 'worker_bj': '工人先锋号线路', 'youth_bj': '青年文明号线路', 'youth_cn': '全国青年文明号线路', 'senior_bj': '敬老爱老示范线路', 'senior_cn': '全国敬老文明号线路'}
SHORT = {'zhuan': '专', 'chang': '昌', 'nei': '内', 'huan': '环', 'bai': '摆', 'bei': '北', 'd0': '零', 'd1': '一', 'd2': '二', 'd3': '三', 'd4': '四', 'd5': '五', 'd6': '六', 'd7': '七', 'd8': '八', 'd9': '九', 'da': '大', 'dong': '东', 'du': '渡', 'fang': '房', 'fu': '副', 'gao': '高', 'gong_jiao': '公交', 'hao': '号', 'huai': '怀', 'kuai': '快', 'kuai_che': '快车', 'lin': '临', 'lu': '路', 'men': '门', 'mi': '密', 'nan': '南', 'ping': '平', 'qu_jian': '区间', 'shun': '顺', 'te': '特', 'tong': '通', 'wai': '外', 'wei': '微', 'xi': '西', 'xian': '线', 'xing': '兴', 'yan': '延', 'ye': '夜', 'ye_ban': '夜班', 'yi': '亦', 'zhi': '支', 'zhuan_xian': '专线'}
SPECIAL = {**HONORS, **{f'brt{i}': f'快速公交{digit}线车' for i,digit in enumerate('一二三四',1)}}

def generate():
    path = Path(__file__).parent / 'colab/synthesis_manifest_numbers.tsv'
    path.parent.mkdir(exist_ok=True)
    with path.open('w', encoding='utf8', newline='') as out:
        out.write('category\trel_path\tlanguage\ttext\treason\tis_short\n')
        for n in range(1,1000):
            out.write(f'route_numbers\tparts/route_numbers/{n}.wav\tZH\t{number_text(n)}\t数字与路整段\t0\n')
        for stem,text in SPECIAL.items():
            out.write(f'route_tokens\tparts/route_tokens/{stem}.wav\tZH\t{text}\t线路前缀或快速公交整句\t0\n')
        for stem,text in SHORT.items():
            out.write(f'route_tokens\tparts/route_tokens/{stem}.wav\tZH\t{text}\t线路短词\t1\n')
    return path

if __name__ == '__main__':
    print(generate())
