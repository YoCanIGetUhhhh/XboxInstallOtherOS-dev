#!/usr/bin/env python3
"""msi.py <qemu-src> (after irq.py): the thread of the disks tells Linux itself that a request has ended.

Before, it only told the main thread, and that one gave the interrupt to the virtual CPU when it came round: one more thread to
wake for each request, and it had to wait for whatever the main thread was doing.  With irq.py an interrupt needs no lock.  Only
a virtual CPU that sleeps is woken with the lock of all devices, and here nobody may wait for that lock: the main thread can have
it and wait for this thread in turn.  So it is only tried, and if it does not work, the main thread does it as before.
UWP_MSI=0 switches it off.
"""
import sys

ROOT = sys.argv[1].rstrip("/") + "/"


def sub(path, pairs):
    s = open(ROOT + path).read()
    for old, new in pairs:
        n = s.count(old)
        if n != 1:
            sys.exit("msi.py: %s: found %d matches for:\n%s" % (path, n, old))
        s = s.replace(old, new)
    open(ROOT + path, "w").write(s)
    print("msi: %s OK" % path)


sub("include/hw/core/cpu.h", [("void cpu_quiet_kick(CPUState *cpu);\n", """void cpu_quiet_kick(CPUState *cpu);
/* The same for a thread that must not wait for the lock.  False: the CPU sleeps, and somebody else has to wake it */
bool cpu_quiet_kick_try(CPUState *cpu);
""")])
sub("system/cpus.c", [("""void qemu_cond_wait_bql(QemuCond *cond)
{
""", """bool cpu_quiet_kick_try(CPUState *cpu)
{
    qatomic_set(&cpu->neg.icount_decr.u16.high, -1);
    smp_mb();
    if (qatomic_read(&cpu->quiet_sleeps)) {
        bool locked = bql_locked();

        if (!locked && qemu_mutex_trylock(&bql) && !bql_spin()) {
            return false;
        }
        qemu_cond_broadcast(cpu->halt_cond);
        if (!locked) {
            qemu_mutex_unlock(&bql);
        }
    }
    return true;
}

void qemu_cond_wait_bql(QemuCond *cond)
{
""")])
sub("include/hw/i386/apic.h", [("void apic_quiet_poll(DeviceState *d);\n", """void apic_quiet_poll(DeviceState *d);
/* An interrupt of a device, for a thread without the lock of all devices.  False: it still has to go the normal way */
bool apic_quiet_msi(uint64_t addr, uint32_t data);
""")])
sub("hw/intc/apic.c", [("""static bool apic_quiet_send(APICCommonState *s, uint32_t val)
{
""", """bool apic_quiet_msi(uint64_t addr, uint32_t data)
{
    static int on = -1;
    uint32_t to[8] = { 0 }, dest = ((addr & MSI_ADDR_DEST_ID_MASK) >> MSI_ADDR_DEST_ID_SHIFT) | (addr >> 32);
    int vector = (data & MSI_DATA_VECTOR_MASK) >> MSI_DATA_VECTOR_SHIFT, mode = (data >> MSI_DATA_DELIVERY_MODE_SHIFT) & 7;
    bool only_one = mode == APIC_DM_LOWPRI, ok = true, any = false;
    APICCommonState *a;

    if (on < 0) {
        const char *e = getenv("UWP_MSI");

        on = !(e && *e == '0');
    }
    if (!on || !quiet_on || (uint32_t)addr >> 20 != 0xfee || (mode != APIC_DM_FIXED && !only_one) ||
        (data >> MSI_DATA_TRIGGER_SHIFT & 1) || max_apic_words > ARRAY_SIZE(to)) {
        return false;
    }
    apic_get_delivery_bitmask(to, dest, (addr >> MSI_ADDR_DEST_MODE_SHIFT) & 1);
    foreach_apic(a, to, if (a->vapic_paddr) { return false; });
    foreach_apic(a, to,
        if (!any || !only_one) {
            CPUState *cpu = CPU(a->cpu);

            any = true;
            apic_reset_bit(a->tmr, vector);
            apic_set_bit(a->irr, vector);
            qatomic_or(&cpu->interrupt_request, CPU_INTERRUPT_POLL);
            ok &= cpu_quiet_kick_try(cpu);
        });
    return any && ok;
}

static bool apic_quiet_send(APICCommonState *s, uint32_t val)
{
""")])
sub("include/hw/virtio/virtio-bus.h", [("""    void (*notify)(DeviceState *d, uint16_t vector);
""", """    void (*notify)(DeviceState *d, uint16_t vector);
    /* The same for a thread without the lock of all devices.  False: the main thread has to do it */
    bool (*notify_quiet)(DeviceState *d, uint16_t vector);
""")])
sub("hw/virtio/virtio-pci.c", [("""static void virtio_pci_save_config(DeviceState *d, QEMUFile *f)
{
""", """bool apic_quiet_msi(uint64_t addr, uint32_t data);         /* hw/intc/apic.c */

static bool virtio_pci_notify_quiet(DeviceState *d, uint16_t vector)
{
    VirtIOPCIProxy *proxy = to_virtio_pci_proxy_fast(d);
    PCIDevice *dev = &proxy->pci_dev;
    MSIMessage msg, again;

    if (!msix_enabled(dev) || vector >= msix_nr_vectors_allocated(dev) || !dev->msix_entry_used[vector] || dev->msix_prepare_message == NULL) {
        return false;
    }
    /* Linux may write a new message at the same time (it masks the vector for that): then two looks differ, or it is masked. */
    msg = msix_get_message(dev, vector);
    smp_mb();
    again = msix_get_message(dev, vector);
    smp_mb();
    if (msg.address != again.address || msg.data != again.data || msix_is_masked(dev, vector)) {
        return false;
    }
    return apic_quiet_msi(msg.address, msg.data);
}

static void virtio_pci_save_config(DeviceState *d, QEMUFile *f)
{
"""), ("    k->notify = virtio_pci_notify;\n", "    k->notify = virtio_pci_notify;\n    k->notify_quiet = virtio_pci_notify_quiet;\n")])
sub("hw/virtio/virtio.c", [("""    trace_virtio_notify_irqfd_deferred_fn(vq->vdev, vq);
    event_notifier_set(notifier);
""", """    trace_virtio_notify_irqfd_deferred_fn(vq->vdev, vq);
    if (vq->vector != VIRTIO_NO_VECTOR) {
        BusState *qbus = qdev_get_parent_bus(DEVICE(vq->vdev));
        VirtioBusClass *k = VIRTIO_BUS_GET_CLASS(qbus);

        if (k->notify_quiet && k->notify_quiet(qbus->parent, vq->vector)) {
            return;
        }
    }
    event_notifier_set(notifier);
""")])
