"""Уменьшенные значки для нижней шкалы из icons.c: python small_icons.py"""
import re
from pathlib import Path
from PIL import Image
P = Path(__file__).resolve().parent.parent / 'Plugin'
t = (P/'icons.c').read_text(encoding='utf-8'); c = '#include "icons.h"\n'; h = (P/'icons.h').read_text(encoding='utf-8')
h = re.sub(r'extern const lv_img_dsc_t icon_(thermo|oil|engine|meter|filter|wind|ecu)_s;\n', '', h)
for n in ('thermo', 'oil', 'engine', 'meter', 'filter', 'wind', 'ecu'):
    w, hh = map(int, re.search(r'icon_%s = .*?\.w = (\d+), \.h = (\d+)' % n, t).groups())
    a = [int(x, 0) for x in re.findall(r'0x[0-9a-fA-F]+|\d+', re.search(r'\b%s_map\[[^\]]*\] = \{(.*?)\}' % n, t, re.S).group(1))]
    k = min(32/w, 30/hh); im = Image.frombytes('L', (w, hh), bytes(a)).resize((round(w*k), round(hh*k)), Image.LANCZOS)
    b = im.tobytes(); c += 'static const uint8_t %s_s_map[] = {%s};\nconst lv_img_dsc_t icon_%s_s = {.header = {.cf = LV_IMG_CF_ALPHA_8BIT, .w = %d, .h = %d}, .data_size = %d, .data = %s_s_map};\n' % (n, ','.join(map(str, b)), n, im.width, im.height, len(b), n)
    h = h.replace('#endif\n', 'extern const lv_img_dsc_t icon_%s_s;\n#endif\n' % n) if h.rstrip().endswith('#endif') else h
(P/'icons_small.c').write_text(c, encoding='utf-8', newline='\n'); (P/'icons.h').write_text(h, encoding='utf-8', newline='\n')
