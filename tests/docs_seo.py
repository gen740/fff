"""Check the published HTML, sitemap and download URLs without a server."""

import json
import struct
from html.parser import HTMLParser
from pathlib import Path
from urllib.parse import urljoin
from xml.etree import ElementTree


class Head(HTMLParser):
    def __init__(self, html):
        super().__init__()
        self.fields = {}
        self.feed(html.split("</head>", 1)[0])

    def handle_starttag(self, tag, attrs):
        a = dict(attrs)
        if tag == "link":
            self.record(a["rel"], a["href"])
        elif tag == "meta" and "content" in a:
            self.record(a.get("name") or a.get("property"), a["content"])
        elif tag == "script":
            assert a["type"] == "application/ld+json"

    def handle_data(self, data):
        if self.lasttag in ("title", "script") and data.strip():
            self.record(self.lasttag, data.strip())

    def record(self, name, value):
        assert value and name not in self.fields, name
        self.fields[name] = value


docs = Path(__file__).resolve().parents[1] / "docs"
base = "https://gen740.github.io/fff/"
pages = {base + p.relative_to(docs).as_posix().removesuffix("index.html"): p
         for p in docs.rglob("*.html")}
sitemap = ElementTree.parse(docs / "sitemap.xml")
ns = "{http://www.sitemaps.org/schemas/sitemap/0.9}"
assert sorted(x.text for x in sitemap.findall(f"{ns}url/{ns}loc")) == sorted(pages)

titles, descriptions, downloads = set(), set(), set()
for url, path in pages.items():
    html = path.read_text()
    head = Head(html).fields
    assert html.count("<h1>") == 1 and "@CONTENT@" not in html, path
    assert head["canonical"] == head["og:url"] == url
    assert head["og:site_name"] == "Faster Fast Float"
    assert head["og:site_name"] in head["title"] and head["og:site_name"] in head["description"]
    assert head["title"] == head["og:title"]
    assert head["description"] == head["og:description"]
    titles.add(head["title"])
    descriptions.add(head["description"])
    assert (path.parent / head["icon"]).is_file()
    assert head["og:image"] == base + "social.png"
    png = (docs / "social.png").read_bytes()
    assert png.startswith(b"\x89PNG\r\n\x1a\n")
    assert struct.unpack(">II", png[16:24]) == (int(head["og:image:width"]), int(head["og:image:height"]))
    assert head["twitter:card"] == "summary_large_image"
    data = json.loads(head["script"])
    assert data["url"] == url and data["description"] == head["description"]
    if url == base:
        assert data["@type"] == "SoftwareSourceCode"
        assert data["name"] == head["og:site_name"] and data["alternateName"] == "fff"
        assert f'<h1>{data["name"]}</h1>' in html
        assert f'href="{data["codeRepository"]}"' in html
        continue

    template = "hint_report.html" if path.name == "index.html" else "format_report.html"
    prefix, suffix = (docs.parent / "bench" / template).read_text().split("@CONTENT@")
    assert html.startswith(prefix) and html.endswith(suffix), path
    assert data["@type"] == "Dataset"
    creator = data["creator"]
    assert creator["@type"] == "Person" and creator["name"] == "gen740"
    assert creator["url"] == "https://github.com/gen740"
    assert data["license"] == "https://creativecommons.org/licenses/by/4.0/"
    assert f'href="{creator["url"]}">{creator["name"]}</a>' in html
    assert f'href="{data["license"]}">CC BY 4.0</a>' in html
    for item in data["distribution"]:
        assert item["@type"] == "DataDownload" and item["encodingFormat"] == "text/csv"
        name = item["contentUrl"].split("/")[-1]
        assert item["contentUrl"] == urljoin(url, name) and f'href="{name}"' in html
        downloads.add(item["contentUrl"])

assert len(titles) == len(descriptions) == len(pages)
assert downloads == {base + p.relative_to(docs).as_posix() for p in docs.rglob("*.csv")}
print(f"Verified {len(pages)} pages and {len(downloads)} CSV downloads against the sitemap and metadata")
