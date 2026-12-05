/*
 * The device type registry (gemu/dev/registry.h) for the Wii build.
 *
 * Upstream's configure generates this file (generated/device_types.c) from
 * the <type> and <part> elements in data/device and data/machine XML, for
 * every family.  The Wii build has no configure, so this is that table cut
 * down to the device models it compiles; keep the entries as configure
 * writes them (sorted by name), and add a family's here with its sources.
 */
#include "gemu/dev/registry.h"
#include <stddef.h>

#ifdef HAVE_X86
extern const GemuDeviceType gemu_cga_type;          /* vga/x86/pc_video_dev.c */
extern const GemuDeviceType gemu_hercules_type;     /* vga/x86/pc_video_dev.c */
extern const GemuDeviceType gemu_i8237_type;        /* hardware/device/controller/i8237_dev.c */
extern const GemuDeviceType gemu_i8253_type;        /* hardware/device/timer/i8253_dev.c */
extern const GemuDeviceType gemu_i8255_type;        /* hardware/device/controller/i8255_dev.c */
extern const GemuDeviceType gemu_i8259_type;        /* hardware/device/controller/i8259_dev.c */
extern const GemuDeviceType gemu_ibm_hdc_type;      /* hardware/device/storage/ibm_hdc_dev.c */
extern const GemuDeviceType ibm5150_switches_type;  /* hardware/machine/x86/machine_ibm5150.c */
extern const GemuDeviceType gemu_ins8250_type;      /* hardware/device/serial/ins8250_dev.c */
extern const GemuDeviceType gemu_mda_type;          /* vga/x86/pc_video_dev.c */
extern const GemuDeviceType gemu_pc_speaker_type;   /* hardware/device/audio/pc_speaker.c */
extern const GemuDeviceType gemu_upd765_type;       /* hardware/device/storage/upd765_dev.c */
#endif

const GemuDeviceTypeEntry gemu_device_type_table[] = {
#ifdef HAVE_X86
    { "cga", &gemu_cga_type },
    { "hercules", &gemu_hercules_type },
    { "i8237", &gemu_i8237_type },
    { "i8253", &gemu_i8253_type },
    { "i8255-pc", &gemu_i8255_type },
    { "i8259", &gemu_i8259_type },
    { "ibm-fixed-disk", &gemu_ibm_hdc_type },
    { "ibm5150-switches", &ibm5150_switches_type },
    { "ins8250", &gemu_ins8250_type },
    { "mda", &gemu_mda_type },
    { "pc-speaker", &gemu_pc_speaker_type },
    { "upd765", &gemu_upd765_type },
#endif
    { NULL, NULL }
};

const GemuMachinePart gemu_machine_part_table[] = {
#ifdef HAVE_X86
    { "ibm5150", "board", "ibm5150-board", NULL, 0 },
    { "ibm5150", "board/cpu", "i8088", NULL, 0 },
    { "ibm5150", "board/switches", "ibm5150-switches", NULL, 2 },
    { "ibm5150", "board/dma", "i8237", NULL, 0 },
    { "ibm5150", "board/pic", "i8259", NULL, 0 },
    { "ibm5150", "board/pit", "i8253", NULL, 0 },
    { "ibm5150", "board/ppi", "i8255-pc", NULL, 0 },
    { "ibm5150", "board/kbd", "ibm5150-keyboard", NULL, 0 },
    { "ibm5150", "board/speaker", "pc-speaker", NULL, 0 },
    { "ibm5150", "isa", "isa", NULL, 4 },
#endif
    { NULL }
};
