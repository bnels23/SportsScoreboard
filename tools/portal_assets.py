"""Pack the real dashboard, retaining a small DEFLATE window for identity clients."""
import base64
import json
import zlib
from pathlib import Path


def render(root, broadcast_demo=False):
    web = root / 'web'
    html = (web / 'index.html').read_text(encoding='utf8')
    if broadcast_demo:
        # The offline editor uses the same controls without the ESP32 transport.
        demo = (root / 'tools' / 'broadcast_demo.js').read_text(encoding='utf8')
        html = html.replace('{{board.js}}', demo)
    for name in ('style.css', 'broadcast.js', 'controls.js', 'board.js', 'dome.css', 'dome.js'):
        html = html.replace('{{' + name + '}}', (web / name).read_text(encoding='utf8'))
    font = base64.b64encode((web / 'Diode.woff').read_bytes()).decode()
    html = html.replace('DIODE_FONT', font)
    if broadcast_demo:
        return html.encode()
    colors = json.loads((web / 'colors.json').read_text(encoding='utf8'))
    return html.replace('TEAM_PALETTE', json.dumps(colors, separators=(',', ':'))).encode()


def build(root, dest):
    data = render(root)
    encoder = zlib.compressobj(9, zlib.DEFLATED, 16 + 12)
    packed = encoder.compress(data) + encoder.flush()
    assert packed[:4] == b'\x1f\x8b\x08\x00'
    assert zlib.decompress(packed[10:-8], -12) == data
    dest.mkdir(parents=True, exist_ok=True)
    file = dest / 'PortalGzip.h'
    body = f'static constexpr size_t PORTAL_SIZE = {len(data)};\n'
    body += 'static const uint8_t PORTAL_GZIP[] PROGMEM = {\n'
    for i in range(0, len(packed), 32):
        body += ','.join(map(str, packed[i:i+32])) + ',\n'
    body += '};\n'
    if not file.exists() or file.read_text() != body:
        file.write_text(body)


if __name__ == '__main__':
    import argparse
    cli = argparse.ArgumentParser()
    cli.add_argument('--output', type=Path, required=True)
    cli.add_argument('--broadcast-demo', action='store_true')
    args = cli.parse_args()
    args.output.write_bytes(render(Path(__file__).resolve().parents[1], args.broadcast_demo))
else:
    Import('env')
    out = Path(env.subst('$BUILD_DIR')) / 'generated'
    build(Path(env.subst('$PROJECT_DIR')), out)
    env.Append(CPPPATH=[str(out)])
