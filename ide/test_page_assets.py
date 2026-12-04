"""The IDE page loads its scripts and styles from the IDE server only, under
a content security policy that runs no inline script.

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
    """The script and stylesheet addresses of a page, and its inline scripts."""

    def __init__(self):
        super().__init__()
        self.urls: list[str] = []
        self.inline_scripts = 0
        self._in_inline_script = False

    def handle_starttag(self, tag, attrs):
        a = dict(attrs)
        if tag == "script" and a.get("src"):
            self.urls.append(a["src"])
        elif tag == "script":
            self._in_inline_script = True
        elif tag == "link" and a.get("rel") == "stylesheet":
            self.urls.append(a["href"])

    def handle_endtag(self, tag):
        if tag == "script":
            self._in_inline_script = False

    def handle_data(self, data):
        if self._in_inline_script and data.strip():
            self.inline_scripts += 1


class PageAssetsTests(unittest.TestCase):

    def setUp(self):
        self.client = TestClient(server.app, base_url="http://127.0.0.1:8080")
        page = self.client.get("/")
        self.assertEqual(page.status_code, 200)
        self.assets = _Assets()
        self.assets.feed(page.text)
        self.urls = self.assets.urls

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

    def test_page_has_no_inline_script(self):
        # the policy would not run it
        self.assertEqual(self.assets.inline_scripts, 0)


class ContentSecurityPolicyTests(unittest.TestCase):

    def setUp(self):
        self.client = TestClient(server.app, base_url="http://127.0.0.1:8080")

    def _directives(self, path: str) -> dict[str, str]:
        policy = self.client.get(path).headers["content-security-policy"]
        return dict(d.strip().split(" ", 1) for d in policy.split(";"))

    def test_page_and_its_assets_carry_the_policy(self):
        for path in ("/", "/static/ide.js", "/api/status"):
            with self.subTest(path=path):
                d = self._directives(path)
                self.assertEqual(d["script-src"], "'self'")
                self.assertEqual(d["object-src"], "'none'")
                self.assertEqual(d["frame-ancestors"], "'none'")
                self.assertNotIn("unsafe", d["default-src"] + d["connect-src"])


if __name__ == "__main__":
    unittest.main()
