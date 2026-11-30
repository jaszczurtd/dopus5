#!/usr/bin/env python3
"""guide2html.py <guide> <output directory> [linked guide...]: an AmigaGuide database as HTML
pages for the help of Linux Opus, which opens them with the browser of the
desktop (Program/help.c). prepare-run.sh runs it.

One page per node: node-<name>.html, the name in lower case with every other
character than a-z and 0-9 as "_" (help.c names a page the same way);
index.html is the first node (the contents). The text stays as the guide
lays it out (in <pre>); links to nodes of the guide become links, the
attributes bold, italic and underline become HTML, the other commands go.
"""
import html
import os
import re
import sys

STYLE = """body { font-family: sans-serif; margin: 1em 2em; background: #fff; color: #111; }
nav { margin-bottom: 1em; }
nav a { margin-right: 1.2em; }
pre { font-family: monospace; font-size: 1em; white-space: pre-wrap; }
a { color: #1a5fb4; }
@media (prefers-color-scheme: dark) {
  body { background: #1e1e1e; color: #ddd; }
  a { color: #78aeed; }
}
"""

ATTRIBUTES = {"b": "<b>", "ub": "</b>", "i": "<i>", "ui": "</i>", "u": "<u>", "uu": "</u>"}
TOKEN = re.compile(r'\\\\|\\@|@\{([^}]*)\}')
NODE = re.compile(r'^@node\s+(?:"([^"]*)"|(\S+))(?:\s+"([^"]*)")?', re.I)


def page_name(node):
    return "node-" + re.sub(r"[^a-z0-9]", "_", node.lower()) + ".html"


def command(text, nodes, linked):
    """HTML for the inside of @{...}"""
    m = re.match(r'\s*"([^"]*)"\s+(\w+)\s*(.*)', text)
    if m:
        label, action, rest = m.group(1), m.group(2).lower(), m.group(3).strip()
        if action in ("link", "alink"):
            target = rest[1:].split('"', 1)[0] if rest.startswith('"') else (rest.split() or [""])[0]
            guide, sep, node = target.rpartition("/")
            if not sep:
                node = nodes.get(node.lower())
                if node:
                    return '<a href="%s">%s</a>' % (page_name(node), html.escape(label))
            else:
                basename = guide.rsplit("/", 1)[-1].rsplit(":", 1)[-1]
                if basename.lower() in linked:
                    folder, targets = linked[basename.lower()]
                    node = targets.get(node.lower())
                    if node:
                        href = "../%s/%s" % (folder, page_name(node))
                        return '<a href="%s">%s</a>' % (html.escape(href, quote=True), html.escape(label))
        return html.escape(label)
    return ATTRIBUTES.get(text.strip().lower(), "")


def line_html(line, nodes, linked):
    out, pos = [], 0
    for m in TOKEN.finditer(line):
        out.append(html.escape(line[pos:m.start()]))
        token = m.group(0)
        if token == "\\\\":
            out.append("\\")
        elif token == "\\@":
            out.append("@")
        else:
            out.append(command(m.group(1), nodes, linked))
        pos = m.end()
    out.append(html.escape(line[pos:]))
    return "".join(out)


def parse(path):
    """[(name, title, [lines])] in the order of the guide"""
    nodes, current = [], None
    with open(path, encoding="latin-1") as f:
        for raw in f:
            line = raw.rstrip("\r\n")
            m = NODE.match(line)
            if m:
                name = m.group(1) if m.group(1) is not None else m.group(2)
                current = (name, m.group(3) or name, [])
                nodes.append(current)
                continue
            if current is None:
                continue
            if re.match(r"^@endnode", line, re.I):
                current = None
                continue
            # commands of a node on lines of their own (@title, @next, @toc ...)
            if re.match(r"^@(?!\{)\w+", line):
                if line.lower().startswith("@title"):
                    t = re.match(r'^@title\s+"?([^"]*)"?', line, re.I)
                    if t:
                        current = (current[0], t.group(1), current[2])
                        nodes[-1] = current
                continue
            current[2].append(line)
    return nodes


def write(nodes, outdir, linked):
    os.makedirs(outdir, exist_ok=True)
    by_name = {n[0].lower(): n[0] for n in nodes}
    index_node = by_name.get("index")
    for i, (name, title, lines) in enumerate(nodes):
        nav = ['<a href="index.html">Contents</a>']
        if index_node:
            nav.append('<a href="%s">Index</a>' % page_name(index_node))
        if i > 0:
            nav.append('<a href="%s">Previous</a>' % page_name(nodes[i - 1][0]))
        if i + 1 < len(nodes):
            nav.append('<a href="%s">Next</a>' % page_name(nodes[i + 1][0]))
        body = "\n".join(line_html(l, by_name, linked) for l in lines).strip("\n")
        page = ('<!doctype html>\n<html lang="en">\n<head>\n<meta charset="utf-8">\n'
                '<meta name="viewport" content="width=device-width, initial-scale=1">\n'
                "<title>%s</title>\n<style>\n%s</style>\n</head>\n<body>\n<nav>%s</nav>\n<pre>%s</pre>\n</body>\n</html>\n"
                % (html.escape(title), STYLE, " ".join(nav), body))
        with open(os.path.join(outdir, page_name(name)), "w", encoding="utf-8") as f:
            f.write(page)
        if i == 0:
            with open(os.path.join(outdir, "index.html"), "w", encoding="utf-8") as f:
                f.write(page)


def main():
    if len(sys.argv) < 3:
        sys.stderr.write("usage: guide2html.py <guide> <output directory> [linked guide...]\n")
        return 2
    nodes = parse(sys.argv[1])
    if not nodes:
        sys.stderr.write("guide2html: no nodes in %s\n" % sys.argv[1])
        return 1
    linked = {}
    for path in sys.argv[3:]:
        filename = os.path.basename(path)
        linked[filename.lower()] = (os.path.splitext(filename)[0], {n[0].lower(): n[0] for n in parse(path)})
    write(nodes, sys.argv[2], linked)
    print("%d pages" % len(nodes))
    return 0


if __name__ == "__main__":
    sys.exit(main())
