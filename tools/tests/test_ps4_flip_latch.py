"""Exercise the actual patched DCE8 completion function with mock IRQs."""
import os
from pathlib import Path
import subprocess
import tempfile
import unittest


class FlipLatchTest(unittest.TestCase):
    def test_irq_ordering(self):
        src = os.getenv("PS4_ACK_SOURCE")
        if not src:
            if os.getenv("PS4_ACK_SOURCE_REQUIRED") == "1":
                self.fail("Missing PS4_ACK_SOURCE")
            self.skipTest("Set PS4_ACK_SOURCE to the ACK source tree")
        patch = (Path(__file__).resolve().parents[2] /
                 "patches/kernel/diagnostic/ack-6.18.21-ps4-flip-latch.patch")
        base = Path("drivers/gpu/drm/amd/amdgpu")
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / base).mkdir(parents=True)
            for name in ("amdgpu.h", "dce_v8_0.c"):
                (root / base / name).write_bytes((Path(src) / base / name).read_bytes())
            subprocess.run(["git", "apply", str(patch)], cwd=root, check=True)
            source = (root / base / "dce_v8_0.c").read_text()
            start = source.index("static void dce_v8_0_finish_flip(")
            end = source.index("\n}", start) + 2
            subprocess.run(["cc", "-std=c11", "-Wall", "-Werror", "-x", "c",
                            "-", "-o", "test"], cwd=root, check=True, text=True,
                           input=MOCK + source[start:end] + CASES)
            subprocess.run(["./test"], cwd=root, check=True)


MOCK = r"""
#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#define CONFIG_X86_PS4 1
enum { CHIP_LIVERPOOL=1, CHIP_GLADIUS=2, AMDGPU_FLIP_NONE=0, AMDGPU_FLIP_SUBMITTED=2 };
struct amdgpu_flip_work { bool async, ps4_flip_deferred; int event, unpin_work; };
struct amdgpu_crtc { int pflip_status, base; struct amdgpu_flip_work *pflip_works; };
struct amdgpu_device { int asic_type; struct {struct amdgpu_crtc *crtcs[1];} mode_info; };
static int pending, events, puts_count, unpins, locked;
#define GRPH_UPDATE__GRPH_SURFACE_UPDATE_PENDING_MASK 1
#define RREG32(x) (assert(locked), pending)
#define DRM_DEBUG_DRIVER(...) ((void)0)
#define pr_info_ratelimited(...) ((void)0)
#define spin_lock_irqsave(l,f) do {assert(!locked); (f) = 1; locked=1;} while(0)
#define spin_unlock_irqrestore(l,f) do {assert(locked && (f)); locked=0;} while(0)
#define drm_crtc_send_vblank_event(c,e) do {assert(locked); events++;} while(0)
#define drm_crtc_vblank_put(c) do {assert(!locked); puts_count++;} while(0)
#define schedule_work(w) do {assert(!locked); unpins++;} while(0)
"""
CASES = r"""
int main(void) {
    for (int chip=0; chip<=2; chip++) for (int async=0; async<=1; async++)
    for (int retry=0; retry<=1; retry++) for (int early=0; early<=1; early++) {
        struct amdgpu_flip_work work = {.event=1, .async=async};
        struct amdgpu_crtc crtc = {.pflip_works=&work, .pflip_status=1};
        struct amdgpu_device dev = {.asic_type=chip, .mode_info.crtcs={&crtc}};
        events=puts_count=unpins=0;
        pending=early;
        dce_v8_0_finish_flip(&dev,0,false);
        crtc.pflip_status=2;
        dce_v8_0_finish_flip(&dev,0,true);
        assert(!events && !unpins && !puts_count && !locked);
        dce_v8_0_finish_flip(&dev,0,false);
        if (chip && !async && early) {
            dce_v8_0_finish_flip(&dev,0,true);
            assert(!events && !unpins && !puts_count && !locked);
            assert(crtc.pflip_works==&work && crtc.pflip_status==2);
            pending=0;
            dce_v8_0_finish_flip(&dev,0,retry);
        }
        assert(events==1 && !crtc.pflip_works && !crtc.pflip_status);
        dce_v8_0_finish_flip(&dev,0,true);
        dce_v8_0_finish_flip(&dev,0,false);
        assert(events==1 && puts_count==1 && unpins==1 && !locked);
    }
}
"""
