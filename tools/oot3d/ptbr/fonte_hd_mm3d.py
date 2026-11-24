"""Pacote de fonte HD do MM3D (font_coverage.zip), porte em Python do forge-assets/src/mm3d_font.rs do upstream
(coccofresco/TriAevum b5774b6b, GPL).

    python -I fonte_hd_mm3d.py <ltn16.gzf do MM3D> <ltn16.qbf HD do SingleScreen> <saída font_coverage.zip>

As folhas A4 da GZFX já vêm em tiles Morton (não são blits como o QBF do OoT3D). Cada folha é ampliada DENSIDADE
vezes; as células com um único código que a fonte HD tem ganham o desenho dela, com uma escala e uma linha de base
para a fonte toda. Avanços, células, UVs e métricas nativos ficam como estão: o runtime troca a folha enviada com
exatamente os bytes nativos (oot3d_native_hd_font_runtime.cpp, triaevum_static_font_coverage_v1).
"""
import hashlib, io, json, struct, sys, zipfile
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'decomp_support/scripts'))
from qbf_font import parse_qbf

DENSIDADE = 4
LETRAS_BASE = 'acemnorsuvwxz'  # sem descendente: a tinta termina na linha de base
LETRAS_CAIXA_ALTA = 'EFHILT'  # topo reto: a tinta cobre a altura das maiúsculas


def _invalida():
    return ValueError('Invalid MM GZFX font contract')


def _u16(b, o):
    if o + 2 > len(b):
        raise _invalida()
    return struct.unpack_from('<H', b, o)[0]


def _u32(b, o):
    if o + 4 > len(b):
        raise _invalida()
    return struct.unpack_from('<I', b, o)[0]


def _pixel(x, y, w):
    m = lambda v: (v & 1) | ((v & 2) << 1) | ((v & 4) << 2)
    return ((y // 8) * (w // 8) + x // 8) * 64 + m(x & 7) + 2 * m(y & 7)


def ler(b, x, y, w):
    p = _pixel(x, y, w)
    return (b[p // 2] >> ((p % 2) * 4)) & 15


def escrever(b, x, y, w, v):
    p = _pixel(x, y, w)
    s = (p % 2) * 4
    b[p // 2] = (b[p // 2] & ~(15 << s) & 0xff) | ((v & 15) << s)


def _limites(dados, w, h):
    x0, y0, x1, y1 = w, h, 0, 0
    for y in range(h):
        for x in range(w):
            if dados[y * w + x] > 0:
                x0, y0, x1, y1 = min(x0, x), min(y0, y), max(x1, x + 1), max(y1, y + 1)
    return (x0, y0, x1, y1) if x1 > x0 and y1 > y0 else None


def _mediana(valores):
    valores = sorted(valores)
    return valores[len(valores) // 2] if valores else None


def _celula_nativa(nativa, cabecalho, ps, pagina, celula, cw, ch):
    at = cabecalho + pagina * ps
    offset, w, h = _u32(nativa, at), _u16(nativa, at + 4), _u16(nativa, at + 6)
    fonte = nativa[offset:offset + w * h // 2]
    esquerda, topo = (celula & 255) * cw, (celula >> 8) * ch
    if len(fonte) != w * h // 2 or w % 8 or esquerda + cw > w or topo + ch > h:
        raise _invalida()
    return [ler(fonte, esquerda + x, topo + y, w) for y in range(ch) for x in range(cw)]


def _metricas(nativa, cabecalho, ps, cw, ch, registros, hd, codigos_hd):
    """(escala, base nativa, base HD) da fonte toda, ou None sem as letras de referência."""
    hw, hh = hd.width, hd.height

    def tinta(letras):
        n, h = [], []
        for codigo in map(ord, letras):
            if codigo not in registros or codigo not in codigos_hd:
                continue
            celula = _celula_nativa(nativa, cabecalho, ps, *registros[codigo], cw, ch)
            ln, lh = _limites(celula, cw, ch), _limites(hd.glyph_coverage(codigos_hd[codigo]), hw, hh)
            if ln and lh:
                n.append((ln[1], ln[3]))
                h.append((lh[1], lh[3]))
        return n, h

    base_n, base_h = tinta(LETRAS_BASE)
    caixa_n, caixa_h = tinta(LETRAS_CAIXA_ALTA)
    valores = (_mediana([v[1] for v in base_n]), _mediana([v[1] for v in base_h]),
               _mediana([v[1] - v[0] for v in caixa_n]), _mediana([v[1] - v[0] for v in caixa_h]))
    if None in valores or not valores[2] or not valores[3]:
        return None
    base_nativa, base_hd, caixa_nativa, caixa_hd = valores
    return caixa_nativa * DENSIDADE / caixa_hd, float(base_nativa * DENSIDADE), float(base_hd)


def preparar(nativa, hd_bytes):
    """→ (bytes do font_coverage.zip, manifesto)."""
    if len(nativa) > 32 << 20 or nativa[:4] != b'GZFX':
        raise _invalida()
    cabecalho, ps, cs = _u16(nativa, 8), _u16(nativa, 10), _u16(nativa, 12)
    paginas, total = _u32(nativa, 16), _u32(nativa, 20)
    cw, ch = _u16(nativa, 38), _u16(nativa, 40)
    if (cabecalho < 48 or ps < 8 or cs < 12 or not 0 < paginas <= 16 or not 0 < total <= 65536
            or not 0 < cw <= 128 or not 0 < ch <= 128 or _u16(nativa, 28) & 0x1ff != 2):
        raise _invalida()
    chars = cabecalho + paginas * ps
    if chars + total * cs > len(nativa):
        raise _invalida()
    registros, anterior = {}, None
    for i in range(total):
        at = chars + i * cs
        codigo, pagina, celula = _u32(nativa, at), _u16(nativa, at + 6), _u16(nativa, at + 10)
        if (anterior is not None and codigo <= anterior) or pagina >= paginas \
                or _u16(nativa, at + 4) > 128 or _u16(nativa, at + 8) > 128:
            raise _invalida()
        anterior = codigo
        registros[codigo] = (pagina, celula)

    hd = parse_qbf(hd_bytes)
    codigos_hd = {r.code: r.glyph_index for r in hd.characters}
    donos = {}
    for codigo, celula in registros.items():
        donos.setdefault(celula, set()).add(codigos_hd.get(codigo, 0xFFFF))
    metricas = _metricas(nativa, cabecalho, ps, cw, ch, registros, hd, codigos_hd)
    hw, hh = hd.width, hd.height
    d = DENSIDADE
    saida = io.BytesIO()
    folhas, trocadas = [], 0
    with zipfile.ZipFile(saida, 'w', zipfile.ZIP_STORED) as z:
        for pagina in range(paginas):
            at = cabecalho + pagina * ps
            offset, w, h = _u32(nativa, at), _u16(nativa, at + 4), _u16(nativa, at + 6)
            if not 0 < w <= 1024 or not 0 < h <= 1024 or w % 8 or h % 8 or offset < chars + total * cs:
                raise _invalida()
            fonte = nativa[offset:offset + w * h // 2]
            if len(fonte) != w * h // 2:
                raise _invalida()
            cobertura = bytearray(w * h * d * d // 2)
            for y in range(h * d):
                for x in range(w * d):
                    escrever(cobertura, x, y, w * d, ler(fonte, x // d, y // d, w))
            for (dona, celula), glifos in sorted(donos.items()):
                if dona != pagina or len(glifos) != 1 or 0xFFFF in glifos:
                    continue
                esquerda, topo = (celula & 255) * cw, (celula >> 8) * ch
                if esquerda + cw > w or topo + ch > h:
                    raise _invalida()
                original = [ler(fonte, esquerda + x, topo + y, w) for y in range(ch) for x in range(cw)]
                ln = _limites(original, cw, ch)
                if not ln:
                    continue
                glifo = hd.glyph_coverage(next(iter(glifos)))
                lh = _limites(glifo, hw, hh)
                if not lh:
                    continue
                x0, y0, x1, y1 = ln
                hx0, hy0, hx1, hy1 = lh
                for y in range(ch * d):
                    for x in range(cw * d):
                        escrever(cobertura, esquerda * d + x, topo * d + y, w * d, 0)
                if metricas:
                    # Uma escala e uma linha de base para a fonte toda; na horizontal o glifo HD fica centrado
                    # na tinta nativa, para os avanços nativos ainda o posicionarem (upstream b5774b6b).
                    escala, base_nativa, base_hd = metricas
                    cx, cy = (x0 + x1) * d / 2.0, base_nativa
                    hxc = (hx0 + hx1) / 2.0
                    for y in range(ch * d):
                        hy = base_hd + (y + 0.5 - cy) / escala
                        if hy < 0 or hy >= hh:
                            continue
                        for x in range(cw * d):
                            hx = hxc + (x + 0.5 - cx) / escala
                            if 0 <= hx < hw:
                                escrever(cobertura, esquerda * d + x, topo * d + y, w * d,
                                         glifo[int(hy) * hw + int(hx)] // 17)
                else:
                    tw, th = (x1 - x0) * d, (y1 - y0) * d
                    for y in range(th):
                        for x in range(tw):
                            alfa = glifo[(hy0 + y * (hy1 - hy0) // th) * hw + hx0 + x * (hx1 - hx0) // tw] // 17
                            escrever(cobertura, (esquerda + x0) * d + x, (topo + y0) * d + y, w * d, alfa)
                trocadas += 1
            original, saida_folha = f'native/{pagina}.a4', f'coverage/{pagina}.a4'
            z.writestr(original, bytes(fonte))
            z.writestr(saida_folha, bytes(cobertura))
            folhas.append({'width': w, 'height': h, 'density': d, 'native_file': original,
                           'coverage_file': saida_folha, 'native_sha256': hashlib.sha256(fonte).hexdigest(),
                           'coverage_sha256': hashlib.sha256(cobertura).hexdigest()})
        if not trocadas:
            raise ValueError('HD font has no compatible MM glyphs')
        manifesto = {'format': 'triaevum_static_font_coverage_v1', 'source_format': 'MM3D GZFX',
                     'source_sha256': hashlib.sha256(nativa).hexdigest(),
                     'coverage_source_sha256': hashlib.sha256(hd_bytes).hexdigest(), 'minimum_output_height': 480,
                     'native_characters': total, 'replaced_cells': trocadas, 'sheets': folhas}
        z.writestr('manifest.json', json.dumps(manifesto))
    return saida.getvalue(), manifesto


if __name__ == '__main__':
    if len(sys.argv) != 4:
        sys.exit(__doc__)
    pacote, manifesto = preparar(Path(sys.argv[1]).read_bytes(), Path(sys.argv[2]).read_bytes())
    Path(sys.argv[3]).write_bytes(pacote)
    print(json.dumps({k: v for k, v in manifesto.items() if k != 'sheets'}))
