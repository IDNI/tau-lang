"""The IDE page loads its scripts and styles from the IDE server only.

Run from the repository root:

    python -m unittest -v ide.test_page_assets
"""
from __future__ import annotations

import re
import unittest
from html.parser import HTMLParser

from starlette.testclient import TestClient

from ide import server


class _Assets(HTMLParser):
    """The script and stylesheet addresses of a page."""

    def __init__(self):
        super().__init__()
        self.urls: list[str] = []

    def handle_starttag(self, tag, attrs):
        a = dict(attrs)
        if tag == "script" and a.get("src"):
            self.urls.append(a["src"])
        elif tag == "link" and a.get("rel") == "stylesheet":
            self.urls.append(a["href"])


class PageAssetsTests(unittest.TestCase):

    def setUp(self):
        self.client = TestClient(server.app, base_url="http://127.0.0.1:8080")
        page = self.client.get("/")
        self.assertEqual(page.status_code, 200)
        assets = _Assets()
        assets.feed(page.text)
        self.urls = assets.urls

    def test_no_asset_comes_from_another_origin(self):
        self.assertTrue(self.urls)
        for url in self.urls:
            with self.subTest(url=url):
                self.assertFalse(re.match(r"^([a-z][a-z0-9+.-]*:|//)", url, re.I),
                                 "loaded from another origin")

    def test_every_asset_is_served(self):
        for url in self.urls:
            with self.subTest(url=url):
                self.assertEqual(self.client.get(url).status_code, 200)

    def test_markdown_renderer_is_served(self):
        self.assertIn("/static/vendor/marked/marked.umd.js", self.urls)


if __name__ == "__main__":
    unittest.main()
