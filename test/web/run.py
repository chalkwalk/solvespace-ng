#!/usr/bin/env python3
# Black-box tests of the web build of solvespace-ng in real browser engines: each scenario
# serves the built page over HTTP, opens it in Playwright's Chromium (as a phone, with touch,
# or as a desktop) and checks what a person would see: the page loads, the UI is drawn, taps
# work, and it comes back after the browser takes its WebGL context away (as phones do when a
# tab goes to the background or memory runs short).
#
# Usage: run.py path/to/bin [scenario-substring]
#   bin holds solvespace-ng.html (a web build: emcmake cmake -DENABLE_NG_GUI=ON).
# Needs Python's playwright with Chromium (pip install playwright; playwright install chromium).
# Exits 0 when every scenario passes, 1 on a failure, 77 when Playwright is missing (skipped).
# Screenshots of failures go to web-failures/ in the working directory.

import functools
import http.server
import os
import re
import struct
import sys
import threading
import zlib

PHONE = "Pixel 7"
OPEN = []  # pages of the running scenario


class Failure(Exception):
    pass


def check(cond, what):
    if not cond:
        raise Failure(what)


def png_colours(data, step=7):
    """How many distinct colours a PNG (8-bit RGB or RGBA, as Chromium writes) has, sampled
    every `step` pixels: a page that draws nothing has one or two."""
    pos, chunks, width, height, channels = 8, [], 0, 0, 4
    while pos < len(data):
        length, kind = struct.unpack(">I4s", data[pos:pos + 8])
        body = data[pos + 8:pos + 8 + length]
        if kind == b"IHDR":
            width, height, depth, colour = struct.unpack(">IIBB", body[:10])
            check(depth == 8 and colour in (2, 6), "unexpected PNG format")
            channels = 3 if colour == 2 else 4
        elif kind == b"IDAT":
            chunks.append(body)
        pos += 12 + length
    raw = zlib.decompress(b"".join(chunks))
    stride = width * channels
    prev = bytearray(stride)
    colours = set()
    for y in range(height):
        f = raw[y * (stride + 1)]
        line = bytearray(raw[y * (stride + 1) + 1:(y + 1) * (stride + 1)])
        for i in range(stride):
            a = line[i - channels] if i >= channels else 0
            b = prev[i]
            c = prev[i - channels] if i >= channels else 0
            if f == 1:
                line[i] = (line[i] + a) & 255
            elif f == 2:
                line[i] = (line[i] + b) & 255
            elif f == 3:
                line[i] = (line[i] + (a + b) // 2) & 255
            elif f == 4:
                p = a + b - c
                pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
                line[i] = (line[i] + (a if pa <= pb and pa <= pc else b if pb <= pc else c)) & 255
        if y % step == 0:
            for x in range(0, width, step):
                colours.add(bytes(line[x * channels:x * channels + 3]))
        prev = line
    return len(colours)


class Page:
    def __init__(self, browser, url, device):
        self.context = browser.new_context(**device)
        self.page = self.context.new_page()
        OPEN.append(self)
        self.errors = []   # uncaught exceptions and aborts
        self.console = []  # console errors
        self.page.on("pageerror", lambda e: self.errors.append(str(e)))
        self.page.on("crash", lambda: self.errors.append("the page crashed"))
        self.page.on("console", lambda m: m.type == "error" and self.console.append(m.text))
        self.page.goto(url)
        self.page.wait_for_function("!document.getElementById('status')", timeout=120000)
        self.settle()

    def settle(self, ms=1500):
        self.page.wait_for_timeout(ms)

    def size(self):
        return self.page.viewport_size

    def tap(self, fx, fy):
        vw = self.size()
        self.page.touchscreen.tap(vw["width"] * fx, vw["height"] * fy)
        self.settle(400)

    def screenshot(self):
        return self.page.screenshot()

    def check_drawn(self, what):
        check(png_colours(self.screenshot()) > 8, "%s: nothing is drawn" % what)

    def check_no_errors(self, what):
        check(not self.errors, "%s: %s" % (what, "; ".join(self.errors)[:300]))

    def close(self):
        self.context.close()


def loads_on_a_phone(browser, url, devices):
    page = Page(browser, url, devices[PHONE])
    page.check_no_errors("loading")
    page.check_drawn("after loading")
    page.tap(0.6, 0.5)
    page.tap(0.6, 0.5)
    page.check_no_errors("after taps")
    page.check_drawn("after taps")


def a_wide_touch_screen_gets_the_tools(browser, url, devices):
    # An unfolded phone or a tablet: as wide as a small desktop, but no keys. The tool shelf is
    # shown, and the side panels stay.
    wide = dict(devices[PHONE])
    wide["viewport"] = wide["screen"] = {"width": 880, "height": 1000}
    page = Page(browser, url, wide)
    layout = page.page.evaluate("Module.ngStartLayout")
    check(layout == {"compact": False, "shelf": True}, "started as %r" % layout)
    page.check_no_errors("loading")
    # A desktop of the same width (a mouse) keeps the shelf hidden.
    page = Page(browser, url, {"viewport": {"width": 880, "height": 1000}})
    layout = page.page.evaluate("Module.ngStartLayout")
    check(layout == {"compact": False, "shelf": False}, "a desktop started as %r" % layout)


def loads_on_a_desktop(browser, url, devices):
    page = Page(browser, url, {"viewport": {"width": 1280, "height": 800}})
    page.check_no_errors("loading")
    page.check_drawn("after loading")


def comes_back_after_losing_its_webgl_context(browser, url, devices):
    page = Page(browser, url, devices[PHONE])
    lost = page.page.evaluate("""() => {
        const gl = document.getElementById('canvas').getContext('webgl2');
        const ext = gl && gl.getExtension('WEBGL_lose_context');
        if(!ext) return false;
        window.ngLoseContext = ext;
        ext.loseContext();
        return true;
    }""")
    check(lost, "WEBGL_lose_context is not available")
    page.settle(500)
    page.console.clear()
    page.page.evaluate("() => window.ngLoseContext.restoreContext()")
    page.settle()
    page.tap(0.6, 0.5)
    page.check_no_errors("after the context came back")
    page.check_drawn("after the context came back")
    gl = [c for c in page.console if "glGetError" in c]
    check(not gl, "GL errors after the context came back: %s" % gl[:3])


def shows_a_crash_on_the_page_with_its_error(browser, url, devices):
    page = Page(browser, url, devices[PHONE])
    # What a crash in the WebAssembly looks like to the page: Emscripten's abort.
    page.page.evaluate("() => setTimeout(() => Module.onAbort('RuntimeError: unreachable'))")
    page.settle(500)
    panel = page.page.locator("#ngerror")
    check(panel.is_visible(), "no error panel is shown")
    text = panel.inner_text()
    check("RuntimeError: unreachable" in text, "the panel lacks the error: %r" % text[:200])
    # Which build it was (version~commit), so a report from a cached old page is told apart.
    check(re.search(r"Build: \S+~[0-9a-f]{8}", text), "the panel lacks the build: %r" % text[:200])
    check(page.page.locator("#ngerror button", has_text="Copy").is_visible(), "no Copy button")
    check(page.page.locator("#ngerror button", has_text="Reload").is_visible(), "no Reload button")


def a_crash_report_names_the_functions(browser, url, devices):
    # A crash's stack names the C++ functions it passed through (the wasm keeps its name
    # section), so a report copied from a phone says where it happened.
    page = Page(browser, url, devices[PHONE])
    names = page.page.evaluate("""async () => {
        const m = await WebAssembly.compileStreaming(fetch('solvespace-ng.wasm'));
        return WebAssembly.Module.customSections(m, 'name').length;
    }""")
    check(names > 0, "the wasm has no function names")
    # And the stack goes deep enough to reach the caller: the abort itself takes three frames
    # of the browser's default ten.
    check(page.page.evaluate("Error.stackTraceLimit") >= 50, "stack traces stop at 10 frames")


def shows_an_uncaught_exception_on_the_page(browser, url, devices):
    page = Page(browser, url, devices[PHONE])
    page.page.evaluate("() => setTimeout(() => { throw new Error('a test of the panel'); })")
    page.settle(500)
    panel = page.page.locator("#ngerror")
    check(panel.is_visible(), "no error panel is shown")
    check("a test of the panel" in panel.inner_text(), "the panel lacks the error")


def a_phone_keyboards_composed_word_is_typed_once(browser, url, devices):
    # Android's keyboard composes a word and sends it whole on every letter; the page takes it
    # once, when the composition ends. Taken in one go, before the app reads the queue.
    page = Page(browser, url, devices[PHONE])
    typed = page.page.evaluate("""() => {
        var k = document.getElementById('keyboard');
        Module.ngTyped = [];
        var input = (data, type, composing) => k.dispatchEvent(new InputEvent('input',
            { data: data, inputType: type, isComposing: composing }));
        k.dispatchEvent(new CompositionEvent('compositionstart', { data: '' }));
        input('2', 'insertCompositionText', true);
        input('25', 'insertCompositionText', true);
        k.dispatchEvent(new CompositionEvent('compositionend', { data: '25' }));
        input('.', 'insertText', false);
        return String.fromCodePoint(...Module.ngTyped);
    }""")
    check(typed == "25.", "typed %r, not '25.'" % typed)
    page.check_no_errors("typing")


SCENARIOS = [loads_on_a_phone, loads_on_a_desktop, a_wide_touch_screen_gets_the_tools,
             comes_back_after_losing_its_webgl_context,
             shows_a_crash_on_the_page_with_its_error, a_crash_report_names_the_functions,
             shows_an_uncaught_exception_on_the_page,
             a_phone_keyboards_composed_word_is_typed_once]


class QuietHandler(http.server.SimpleHTTPRequestHandler):
    def log_message(self, *args):
        pass


def main():
    if len(sys.argv) < 2:
        print("usage: run.py path/to/bin [filter]")
        return 2
    root = os.path.abspath(sys.argv[1])
    only = sys.argv[2] if len(sys.argv) > 2 else ""
    try:
        from playwright.sync_api import sync_playwright
    except ImportError:
        print("web tests skipped: playwright not installed")
        return 77
    server = http.server.ThreadingHTTPServer(
        ("127.0.0.1", 0), functools.partial(QuietHandler, directory=root))
    threading.Thread(target=server.serve_forever, daemon=True).start()
    url = "http://127.0.0.1:%d/solvespace-ng.html" % server.server_port
    failed = 0
    with sync_playwright() as p:
        # SwiftShader: WebGL 2 without a GPU, as on CI.
        browser = p.chromium.launch(args=["--enable-unsafe-swiftshader", "--use-angle=swiftshader"])
        for scenario in SCENARIOS:
            if only not in scenario.__name__:
                continue
            try:
                scenario(browser, url, p.devices)
                print("  OK   web/%s" % scenario.__name__)
            except Exception as e:
                failed += 1
                print("  NG   web/%s: %s" % (scenario.__name__, str(e).splitlines()[0]))
                if OPEN:
                    os.makedirs("web-failures", exist_ok=True)
                    OPEN[-1].page.screenshot(path="web-failures/%s.png" % scenario.__name__)
            finally:
                for page in OPEN:
                    page.close()
                OPEN.clear()
        browser.close()
    server.shutdown()
    print("web: %s" % ("all passed" if not failed else "%d failed" % failed))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
