"""Exercise the production allocation helpers with a simulated linear heap."""
from pathlib import Path
import subprocess
import tempfile

source = (Path(__file__).resolve().parents[1] / "overlay/platform/3ds/godot_3ds.cpp").read_text()
helpers = source[source.index("static std::atomic<void *> overflow_block"):source.index("static void log_heap_budget")]
code = """
#include <atomic>
#include <cassert>
#include <cstdlib>
#include <cstring>
static size_t available;
size_t linearSpaceFree() { return available; }
void *linearAlloc(size_t n) { return malloc(n); }
void linearFree(void *p) { free(p); }
""" + helpers + """
int main() {
    constexpr size_t request = 2116824;
    available = 3*1024*1024 + request - 1;
    assert(!pue_try_overflow(request));
    available = 6775808;
    assert(!pue_try_overflow(164));
    assert(!pue_try_overflow(4*1024*1024));
    auto *p = static_cast<unsigned char *>(pue_try_overflow(request));
    assert(p && !pue_try_overflow(request));
    p[0] = 23;
    p[request-1] = 37;
    assert(pue_resize_unpadded(p, request) == p);
    auto *q = static_cast<unsigned char *>(pue_resize_unpadded(p, request+128));
    assert(q && q[0] == 23 && q[request-1] == 37);
    assert(!pue_release_overflow(q));
    free(q);
    void *r = pue_try_overflow(request);
    assert(r && !pue_resize_unpadded(r, 0));
    void *s = pue_try_overflow(request);
    assert(s && pue_release_overflow(s));
}
"""
with tempfile.TemporaryDirectory() as d:
    exe = Path(d) / "test"
    subprocess.run(["g++", "-std=c++17", "-x", "c++", "-", "-o", str(exe)], input=code, text=True, check=True)
    subprocess.run([str(exe)], check=True)
    print("PASS simulated overflow allocation, reserve, ownership, growth and reuse")
