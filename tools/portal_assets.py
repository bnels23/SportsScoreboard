"""Build a gzip copy of the dashboard for clients that advertise gzip."""
from pathlib import Path
import gzip
import re

Import("env")
root = Path(env.subst("$PROJECT_DIR"))
header = (root / "include" / "WebPortal.h").read_text(encoding="utf8")
html = re.search(r'INDEX_HTML\[\] PROGMEM = R"rawliteral\((.*?)\)rawliteral";', header, re.S)[1]
packed = gzip.compress(html.encode(), compresslevel=9, mtime=0)
out = Path(env.subst("$BUILD_DIR")) / "generated"
out.mkdir(parents=True, exist_ok=True)
file = out / "PortalGzip.h"
body = "static const uint8_t PORTAL_GZIP[] PROGMEM = {\n"
for i in range(0, len(packed), 32):
    body += ",".join(str(x) for x in packed[i:i+32]) + ",\n"
body += "};\n"
if not file.exists() or file.read_text() != body:
    file.write_text(body)
env.Append(CPPPATH=[str(out)])
