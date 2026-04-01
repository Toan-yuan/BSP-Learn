import http.server
import os
import sys
import urllib.parse
from io import BytesIO

CSS = """
:root{--bg:#0d0a14;--surface:#16121f;--surface2:#1e1829;--border:rgba(255,120,180,.12);--pink:#ff6b9d;--pink-light:#ffa0c4;--pink-glow:rgba(255,107,157,.25);--pink-deep:#d4467a;--accent:#ff9ed8;--accent2:#c084fc;--text:#f0e6f0;--dim:#9888a8;--white:#fff}
*{box-sizing:border-box;margin:0;padding:0}
body{font-family:'Noto Sans SC',system-ui,sans-serif;background:var(--bg);color:var(--text);min-height:100vh}
body::before{content:'';position:fixed;inset:0;background:radial-gradient(ellipse 80% 50% at 50% -20%,rgba(255,107,157,.08),transparent 70%);pointer-events:none;z-index:0}
.shell{position:relative;z-index:1;max-width:900px;margin:0 auto;padding:40px 20px 60px}
h1{font-weight:900;font-size:clamp(1.4rem,4vw,2.2rem);background:linear-gradient(135deg,var(--pink),var(--pink-light),var(--accent2));-webkit-background-clip:text;-webkit-text-fill-color:transparent;text-align:center;margin-bottom:8px;letter-spacing:2px}
.subtitle{text-align:center;color:var(--dim);font-size:.9rem;margin-bottom:32px}
.badge{display:block;text-align:center;margin-bottom:16px}
.badge span{display:inline-block;background:linear-gradient(135deg,var(--pink),var(--accent2));color:#fff;font-size:10px;font-weight:700;letter-spacing:2px;padding:5px 16px;border-radius:20px;text-transform:uppercase}
.grid{display:grid;grid-template-columns:repeat(auto-fill,minmax(250px,1fr));gap:12px}
a.card{display:block;background:var(--surface);border:1px solid var(--border);border-radius:14px;padding:18px 20px;text-decoration:none;color:var(--text);transition:all .3s ease;position:relative;overflow:hidden}
a.card::before{content:'';position:absolute;top:0;left:0;right:0;height:2px;background:linear-gradient(90deg,transparent,var(--pink),var(--accent2),transparent)}
a.card:hover{transform:translateY(-3px);border-color:var(--pink);box-shadow:0 8px 30px var(--pink-glow)}
.card-icon{font-size:28px;margin-bottom:8px}
.card-name{font-size:14px;font-weight:700;color:var(--white);margin-bottom:4px}
.card-type{font-size:12px;color:var(--dim)}
.back{display:inline-block;color:var(--pink);font-size:13px;margin-bottom:20px;text-decoration:none}
.back:hover{text-decoration:underline}
footer{text-align:center;margin-top:40px;padding-top:20px;border-top:1px solid var(--border);color:var(--dim);font-size:12px}
"""

ICONS = {
    'camera': '\U0001f4f7', 'audio': '\U0001f50a', 'display': '\U0001f5a5',
    'video': '\U0001f3ac', 'gpu': '\U0001f3ae', 'power': '\u26a1',
    'storage': '\U0001f4be', 'usb': '\U0001f50c', 'network': '\U0001f310',
    'qualcomm': '\U0001f4f1', 'android': '\U0001f916',
    '\u591a\u5a92\u4f53': '\U0001f3b5', 'bsp': '\U0001f680',
}

def get_icon(name, is_dir):
    lower = name.lower()
    if lower.endswith('.html'):
        return '\U0001f5fa\ufe0f', '\u77e5\u8bc6\u5730\u56fe'
    if lower.endswith('.md'):
        return '\U0001f4dd', '\u6587\u6863'
    if lower.endswith('.c') or lower.endswith('.cpp'):
        return '\U0001f4bb', '\u4ee3\u7801\u6a21\u677f'
    if lower.endswith('.sh'):
        return '\U0001f527', '\u811a\u672c'
    if lower.endswith('.py'):
        return '\U0001f40d', 'Python'
    for key, ic in ICONS.items():
        if key in lower:
            return ic, '\u76ee\u5f55' if is_dir else '\u6587\u4ef6'
    return ('\U0001f4c1' if is_dir else '\U0001f4c4'), ('\u76ee\u5f55' if is_dir else '\u6587\u4ef6')


class UTF8Handler(http.server.SimpleHTTPRequestHandler):
    def translate_path(self, path):
        path = urllib.parse.unquote(path, encoding='utf-8')
        return super().translate_path(path)

    def list_directory(self, path):
        try:
            entries = sorted(os.listdir(path), key=lambda a: a.lower())
        except OSError:
            self.send_error(404, "No permission")
            return None

        rel = os.path.relpath(path, self.directory).replace('\\', '/')
        is_root = (rel == '.')

        parts = []
        parts.append('<!DOCTYPE html><html lang="zh-CN"><head>')
        parts.append('<meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">')

        if is_root:
            parts.append('<title>BSP \u9a71\u52a8\u5f00\u53d1\u77e5\u8bc6\u5e93</title>')
        else:
            dir_name = os.path.basename(path.rstrip(os.sep))
            parts.append(f'<title>{dir_name}</title>')

        parts.append(f'<style>{CSS}</style>')
        parts.append('</head><body><div class="shell">')

        if not is_root:
            parent = urllib.parse.quote(os.path.dirname('/' + rel) + '/', encoding='utf-8')
            dir_name = os.path.basename(path.rstrip(os.sep))
            parts.append(f'<a class="back" href="{parent}">\u2190 \u8fd4\u56de\u4e0a\u7ea7</a>')
            parts.append(f'<h1>{dir_name}</h1>')
        else:
            parts.append('<div class="badge"><span>KNOWLEDGE BASE</span></div>')
            parts.append('<h1>BSP \u9a71\u52a8\u5f00\u53d1\u77e5\u8bc6\u5e93</h1>')
            parts.append('<p class="subtitle">13 \u4e2a\u6280\u672f\u9886\u57df \u00b7 372+ \u6587\u4ef6 \u00b7 \u70b9\u51fb\u8fdb\u5165\u5404\u77e5\u8bc6\u5e93</p>')

        parts.append('<div class="grid">')
        for name in entries:
            if name.startswith('.') or name == '__pycache__' or name == 'server.py':
                continue
            full = os.path.join(path, name)
            href = urllib.parse.quote(name, encoding='utf-8')
            is_dir = os.path.isdir(full)
            if is_dir:
                href += '/'
            icon, ftype = get_icon(name, is_dir)
            parts.append(f'<a class="card" href="{href}">')
            parts.append(f'<div class="card-icon">{icon}</div>')
            parts.append(f'<div class="card-name">{name}</div>')
            parts.append(f'<div class="card-type">{ftype}</div>')
            parts.append('</a>')

        parts.append('</div>')
        parts.append('<footer>BSP \u9a71\u52a8\u5f00\u53d1\u77e5\u8bc6\u5e93 \u00b7 Toan</footer>')
        parts.append('</div></body></html>')

        html = '\n'.join(parts)
        encoded = html.encode('utf-8')
        f = BytesIO()
        f.write(encoded)
        f.seek(0)
        self.send_response(200)
        self.send_header("Content-type", "text/html; charset=utf-8")
        self.send_header("Content-Length", str(len(encoded)))
        self.end_headers()
        return f


if __name__ == '__main__':
    port = int(sys.argv[1]) if len(sys.argv) > 1 else 8800
    os.chdir(os.path.dirname(os.path.abspath(__file__)))
    with http.server.HTTPServer(('', port), UTF8Handler) as httpd:
        print(f'Serving at http://localhost:{port}/')
        httpd.serve_forever()
