#!/usr/bin/env python3
"""Miniaturas de OrcaSlicer para la pantalla ARQUIS / MKS (script de posprocesado).

Orca no escribe el formato que lee este firmware, asi que este script toma la miniatura PNG que Orca incrusta en el G-code y la
sustituye por el formato MKS, colocado al PRINCIPIO del archivo:

    ;;simage:  100 x 100 pixeles     (la pantalla busca esta marca en los primeros 512 bytes)
    ;;gimage:  200 x 200 pixeles     (la imagen que se ve)

Cada pixel son 4 cifras hexadecimales RGB565 con el byte BAJO primero; cada fila termina en "\\rM10086 ;". El bloque mide
exactamente PREVIEW_SIZE bytes (draw_ui.h), que el firmware descuenta al calcular el porcentaje. "0000" = transparente.

Orca:  Ajustes de impresora > Miniaturas G-code:  200x200/PNG
       Ajustes de proceso > Otros > Scripts de posprocesado:  "C:\\...\\python.exe" "C:\\...\\orca_mks.py"
Uso manual:  python orca_mks.py archivo.gcode        (modifica el archivo). Solo usa la biblioteca estandar de Python.
"""
import base64, os, re, struct, sys, zlib

PREVIEW_SIZE = 202720                       # draw_ui.h: bytes que ocupan las dos imagenes MKS
SIZES = ((b";;simage:", 100), (b";;gimage:", 200))
THUMB = re.compile(rb"^; thumbnail begin (\d+)x(\d+) \d+[ \t]*\r?\n(.*?)^; thumbnail end[ \t]*\r?\n", re.S | re.M)
WRAPPED = re.compile(rb"(?:^; THUMBNAIL_BLOCK_START[ \t]*\r?\n)(?:(?!; THUMBNAIL_BLOCK_END).)*?^; THUMBNAIL_BLOCK_END[ \t]*\r?\n", re.S | re.M)


class ThumbError(Exception):
    pass


def decode_png(data):
    """PNG de 8 bits sin entrelazado (RGB, RGBA, gris o gris+alfa) -> (ancho, alto, [(r, g, b, a), ...])."""
    if data[:8] != b"\x89PNG\r\n\x1a\n":
        raise ThumbError("la miniatura no es un PNG")
    pos, idat, head = 8, [], None
    while pos + 8 <= len(data):
        length, kind = struct.unpack(">I4s", data[pos:pos + 8])
        body = data[pos + 8:pos + 8 + length]
        if kind == b"IHDR":
            head = struct.unpack(">IIBBBBB", body)
        elif kind == b"IDAT":
            idat.append(body)
        elif kind == b"IEND":
            break
        pos += 12 + length
    if not head:
        raise ThumbError("PNG sin cabecera")
    width, height, depth, color, _, _, interlace = head
    channels = {0: 1, 2: 3, 4: 2, 6: 4}.get(color)
    if depth != 8 or interlace or not channels:
        raise ThumbError("PNG no admitido (se esperan 8 bits sin entrelazado)")
    raw = zlib.decompress(b"".join(idat))
    stride = width * channels
    if len(raw) != (stride + 1) * height:
        raise ThumbError("PNG incompleto")
    prev, pixels = bytearray(stride), []
    for y in range(height):
        kind = raw[y * (stride + 1)]
        line = bytearray(raw[y * (stride + 1) + 1:(y + 1) * (stride + 1)])
        if kind > 4:
            raise ThumbError("PNG con un filtro desconocido")
        for i in range(stride):
            left = line[i - channels] if i >= channels else 0
            up = prev[i]
            corner = prev[i - channels] if i >= channels else 0
            if kind == 1:
                add = left
            elif kind == 2:
                add = up
            elif kind == 3:
                add = (left + up) // 2
            elif kind == 4:
                p = left + up - corner
                pa, pb, pc = abs(p - left), abs(p - up), abs(p - corner)
                add = left if pa <= pb and pa <= pc else up if pb <= pc else corner
            else:
                add = 0
            line[i] = (line[i] + add) & 255
        for x in range(width):
            c = line[x * channels:(x + 1) * channels]
            if channels == 4:
                pixels.append((c[0], c[1], c[2], c[3]))
            elif channels == 3:
                pixels.append((c[0], c[1], c[2], 255))
            elif channels == 2:
                pixels.append((c[0], c[0], c[0], c[1]))
            else:
                pixels.append((c[0], c[0], c[0], 255))
        prev = line
    return width, height, pixels


def resize(image, side):
    """Ajusta la imagen a side x side sin deformarla (centrada, bordes transparentes), promediando por areas."""
    width, height, pixels = image
    scale = min(side / width, side / height)
    w, h = max(1, round(width * scale)), max(1, round(height * scale))
    ox, oy = (side - w) // 2, (side - h) // 2
    out = [(0, 0, 0, 0)] * (side * side)
    for y in range(h):
        y0 = y * height // h
        y1 = max(y0 + 1, (y + 1) * height // h)
        for x in range(w):
            x0 = x * width // w
            x1 = max(x0 + 1, (x + 1) * width // w)
            r = g = b = a = 0
            for yy in range(y0, y1):
                for p in pixels[yy * width + x0:yy * width + x1]:
                    r += p[0] * p[3]
                    g += p[1] * p[3]
                    b += p[2] * p[3]
                    a += p[3]
            if a:
                count = (y1 - y0) * (x1 - x0)
                out[(y + oy) * side + x + ox] = (r // a, g // a, b // a, a // count)
    return out


def pixel_hex(pixel):
    r, g, b, a = pixel
    if a < 128:
        return "0000"                        # el firmware lo pinta con el color de fondo
    value = (r >> 3) << 11 | (g >> 2) << 5 | b >> 3
    if value == 0:
        value = 0x0020                       # negro opaco: casi negro, para que no se tome por transparente
    return "%02x%02x" % (value & 0xFF, value >> 8)


def mks_block(image):
    parts = []
    for tag, side in SIZES:
        pixels = resize(image, side)
        parts.append(tag)
        for y in range(side):
            parts.append("".join(pixel_hex(p) for p in pixels[y * side:(y + 1) * side]).encode())
            parts.append(b"\rM10086 ;")
        parts.append(b"\r")
    block = b"".join(parts)
    assert len(block) == PREVIEW_SIZE, len(block)
    return block


def convert(gcode):
    """Devuelve el G-code convertido, o None si ya estaba convertido."""
    if gcode.startswith(SIZES[0][0]):
        return None
    best = None
    for m in THUMB.finditer(gcode):
        area = int(m.group(1)) * int(m.group(2))
        if best is None or area > best[0]:
            best = (area, m.group(3))
    if best is None:
        raise ThumbError("el G-code no trae ninguna miniatura PNG. En Orca: Ajustes de impresora > Miniaturas G-code > 200x200/PNG")
    try:
        png = base64.b64decode(b"".join(line.lstrip(b"; \t").strip() for line in best[1].splitlines()), validate=True)
    except ValueError:
        raise ThumbError("la miniatura PNG esta danada")
    block = mks_block(decode_png(png))
    # se quitan las miniaturas originales (ya no sirven y alargan el archivo)
    rest = THUMB.sub(b"", WRAPPED.sub(b"", gcode))
    return block + rest


def main(argv):
    if len(argv) < 2:
        print(__doc__)
        return 2
    path = argv[-1]                          # Orca pasa la ruta del G-code como ultimo argumento
    try:
        with open(path, "rb") as f:
            gcode = f.read()
        result = convert(gcode)
        if result is None:
            return 0
        temp = path + ".arquis.tmp"
        with open(temp, "wb") as f:
            f.write(result)
        os.replace(temp, path)
    except (OSError, ThumbError, zlib.error) as error:
        print("orca_mks: %s" % error, file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
