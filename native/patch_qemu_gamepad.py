"""1. A gamepad for the virtual PC (native/qemu_gamepad.c -> qemu-src/hw/virtio/virtio-gamepad.c): -device virtio-gamepad-pci
2. Which mouse does the system in the virtual PC have a driver for?  Windows has none for the tablet (virtio-tablet), so its
   pointer never moved.  It uses the PS/2 mouse that every PC has: see qemu_dll_mouse_wish() in uwp_display.c."""
import os
import shutil
import sys

here = os.path.dirname(os.path.abspath(__file__))
shutil.copy(os.path.join(here, "qemu_gamepad.c"), "qemu-src/hw/virtio/virtio-gamepad.c")
p = "qemu-src/hw/virtio/meson.build"
s = open(p).read()
a = "virtio_pci_ss.add(when: 'CONFIG_VIRTIO_INPUT', if_true: files('virtio-input-pci.c'))\n"
if s.count(a) != 1:
    sys.exit("patch_qemu_gamepad: the list of files in hw/virtio/meson.build was not found")
open(p, "w").write(s.replace(a, a.replace("'virtio-input-pci.c'", "'virtio-input-pci.c', 'virtio-gamepad.c'")))


def sub(path, pairs):
    s = open(path).read()
    for old, new in pairs:
        if s.count(old) != 1:
            sys.exit("patch_qemu_gamepad: %s: expected 1 match, found %d for:\n%s" % (path, s.count(old), old))
        s = s.replace(old, new)
    open(path, "w").write(s)


sub("qemu-src/include/hw/input/ps2.h", [("""void ps2_queue(PS2State *s, int b);
""", """void ps2_queue(PS2State *s, int b);

/* The system uses the PS/2 mouse and still has no driver for the tablet, some time after its start */
extern bool uwp_tablet_driver;
bool uwp_only_ps2_mouse(void);
""")])
sub("qemu-src/hw/input/ps2.c", [("""void ps2_mouse_fake_event(PS2MouseState *s)
""", """/*
 * Linux begins with the PS/2 mouse, too, and loads the driver of the tablet a moment later.  Windows never has one.
 * 45 s are long enough for a Linux that starts from a slow disk; a driver that comes later is seen all the same.
 */
bool uwp_tablet_driver;
static int64_t uwp_ps2_mouse_since;     /* the first time since the start of the virtual PC that the mouse was turned on, us */

bool uwp_only_ps2_mouse(void)
{
    int64_t since = qatomic_read(&uwp_ps2_mouse_since);

    return since && !qatomic_read(&uwp_tablet_driver) && g_get_monotonic_time() - since > 45 * G_USEC_PER_SEC;
}

void ps2_mouse_fake_event(PS2MouseState *s)
"""), ("""        case AUX_ENABLE_DEV:
            s->mouse_status |= MOUSE_STATUS_ENABLED;
""", """        case AUX_ENABLE_DEV:
            s->mouse_status |= MOUSE_STATUS_ENABLED;
            if (!uwp_ps2_mouse_since) {
                qatomic_set(&uwp_ps2_mouse_since, g_get_monotonic_time());
            }
"""), ("""    trace_ps2_mouse_reset(s);
""", """    trace_ps2_mouse_reset(s);
    qatomic_set(&uwp_ps2_mouse_since, 0);
""")])
sub("qemu-src/hw/input/virtio-input-hid.c", [("""#include "ui/console.h"
""", """#include "ui/console.h"
#include "hw/input/ps2.h"
"""), ("""    VirtIOInputHID *vhid = VIRTIO_INPUT_HID(vinput);

    if (vinput->active) {
""", """    VirtIOInputHID *vhid = VIRTIO_INPUT_HID(vinput);

    if (object_dynamic_cast(OBJECT(vinput), TYPE_VIRTIO_TABLET)) {
        qatomic_set(&uwp_tablet_driver, vinput->active);
    }
    if (vinput->active) {
""")])
print("patch_qemu_gamepad: OK")
