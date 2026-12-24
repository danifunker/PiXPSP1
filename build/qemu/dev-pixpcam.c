/*
 * A USB video class camera for tests: the descriptors of the virtual camera
 * of VMware Fusion on ARM64 ("VMware Virtual USB Video Device", 0e0f:000b,
 * as a guest read them on 2026-12-23), and a moving test picture in place
 * of a camera.
 *
 * High speed, UVC 1.0. Interface 0 is the control interface (a camera
 * terminal and an output terminal), interface 1 the streaming interface:
 * alternate setting 0 has no endpoint, alternate setting 1 an isochronous
 * IN endpoint of 3 x 1024 bytes a microframe. One format, uncompressed
 * NV12, one frame size, 640 x 480, 30 pictures a second and slower.
 *
 * The guest negotiates with the probe and commit controls of the streaming
 * interface, selects alternate setting 1 and reads the endpoint: each
 * packet is a payload header of 12 bytes (frame toggle, end of frame, a
 * presentation time) and a piece of the picture.
 *
 * Copy to hw/usb/ and add to hw/usb/meson.build beside dev-audio.c
 * (build/qemu/usb-pixpcam.patch).   -device usb-pixpcam[,debug=1]
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "qemu/osdep.h"
#include "qemu/module.h"
#include "qemu/timer.h"
#include "hw/core/qdev-properties.h"
#include "hw/usb/usb.h"
#include "migration/vmstate.h"
#include "desc.h"
#include "qom/object.h"

#define TYPE_USB_PIXPCAM "usb-pixpcam"
OBJECT_DECLARE_SIMPLE_TYPE(USBPixpCamState, USB_PIXPCAM)

#define CAM_WIDTH               640
#define CAM_HEIGHT              480
#define CAM_FRAME_SIZE          (CAM_WIDTH * CAM_HEIGHT * 3 / 2)
#define CAM_PACKET_SIZE         3072
#define CAM_HEADER_SIZE         12
#define CAM_INTERVAL_DEFAULT    333333          /* 100 ns units: 30 a second */
#define CAM_INTERVAL_MAXIMUM    666666

#define UVC_SET_CUR             0x01
#define UVC_GET_CUR             0x81
#define UVC_GET_MIN             0x82
#define UVC_GET_MAX             0x83
#define UVC_GET_RES             0x84
#define UVC_GET_LEN             0x85
#define UVC_GET_INFO            0x86
#define UVC_GET_DEF             0x87

#define UVC_VS_PROBE_CONTROL    1
#define UVC_VS_COMMIT_CONTROL   2
#define UVC_CONTROL_SIZE        26

struct USBPixpCamState {
    USBDevice dev;
    uint32_t debug;
    int altset;
    uint8_t probe[UVC_CONTROL_SIZE];
    uint8_t commit[UVC_CONTROL_SIZE];
    uint8_t *frame;
    uint32_t offset;                    /* of the next piece; the frame size when none is being sent */
    uint32_t number;
    uint8_t toggle;
    int64_t next;                       /* when the next picture is due, virtual ns */
    uint32_t interval;
    uint32_t packets;
};

enum {
    STRING_NULL,
    STRING_MANUFACTURER,
    STRING_PRODUCT,
    STRING_SERIALNUMBER,
};

static const USBDescStrings usb_pixpcam_stringtable = {
    [STRING_MANUFACTURER]       = "VMware",
    [STRING_PRODUCT]            = "VMware Virtual USB Video Device",
    [STRING_SERIALNUMBER]       = "1",
};

static const USBDescIface desc_iface_pixpcam[] = {
    {
        .bInterfaceNumber              = 0,
        .bNumEndpoints                 = 0,
        .bInterfaceClass               = 0x0e,
        .bInterfaceSubClass            = 0x01,
        .ndesc                         = 3,
        .descs = (USBDescOther[]) {
            {
                /* the header of the control interface: UVC 1.0, one streaming interface, number 1 */
                .data = (uint8_t[]) {
                    0x0d, 0x24, 0x01, 0x00, 0x01, 0x28, 0x00, 0x4f, 0x34, 0x04, 0x00, 0x01, 0x01,
                }
            }, {
                /* terminal 1: a camera, none of its controls */
                .data = (uint8_t[]) {
                    0x12, 0x24, 0x02, 0x01, 0x01, 0x02, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x03,
                    0xff, 0xff, 0xff,
                }
            }, {
                /* terminal 2: the stream, fed by terminal 1 */
                .data = (uint8_t[]) {
                    0x09, 0x24, 0x03, 0x02, 0x01, 0x01, 0x00, 0x01, 0x00,
                }
            },
        },
    }, {
        .bInterfaceNumber              = 1,
        .bAlternateSetting             = 0,
        .bNumEndpoints                 = 0,
        .bInterfaceClass               = 0x0e,
        .bInterfaceSubClass            = 0x02,
        .ndesc                         = 4,
        .descs = (USBDescOther[]) {
            {
                /* the header of the streaming interface: one format, endpoint 0x82 */
                .data = (uint8_t[]) {
                    0x0e, 0x24, 0x01, 0x01, 0x71, 0x00, 0x82, 0x00, 0x02, 0x00, 0x00, 0x00, 0x01, 0x00,
                }
            }, {
                /* format 1: uncompressed, NV12, 12 bits a pixel */
                .data = (uint8_t[]) {
                    0x1b, 0x24, 0x04, 0x01, 0x01, 0x4e, 0x56, 0x31, 0x32, 0x00, 0x00, 0x10, 0x00, 0x80, 0x00,
                    0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71, 0x0c, 0x01, 0x00, 0x00, 0x02, 0x00,
                }
            }, {
                /* frame 1: 640 x 480, 460800 bytes, ten intervals from 30 to 15 a second */
                .data = (uint8_t[]) {
                    0x42, 0x24, 0x05, 0x01, 0x00, 0x80, 0x02, 0xe0, 0x01, 0x00, 0xc0, 0x4b, 0x03, 0x00, 0x80,
                    0x97, 0x06, 0x00, 0x08, 0x07, 0x00, 0x15, 0x16, 0x05, 0x00, 0x0a, 0x15, 0x16, 0x05, 0x00,
                    0x16, 0x73, 0x05, 0x00, 0x67, 0xde, 0x05, 0x00, 0x9a, 0x5b, 0x06, 0x00, 0x5e, 0xa2, 0x06,
                    0x00, 0x1e, 0x44, 0x07, 0x00, 0xeb, 0x07, 0x08, 0x00, 0x23, 0x7a, 0x08, 0x00, 0x68, 0x89,
                    0x09, 0x00, 0x2a, 0x2c, 0x0a, 0x00,
                }
            }, {
                /* colour matching */
                .data = (uint8_t[]) {
                    0x06, 0x24, 0x0d, 0x01, 0x01, 0x04,
                }
            },
        },
    }, {
        .bInterfaceNumber              = 1,
        .bAlternateSetting             = 1,
        .bNumEndpoints                 = 1,
        .bInterfaceClass               = 0x0e,
        .bInterfaceSubClass            = 0x02,
        .eps = (USBDescEndpoint[]) {
            {
                .bEndpointAddress      = USB_DIR_IN | 0x02,
                .bmAttributes          = 0x05,
                .wMaxPacketSize        = 0x1400,
                .bInterval             = 1,
            },
        }
    }
};

static const USBDescIfaceAssoc desc_assoc_pixpcam[] = {
    {
        .bFirstInterface               = 0,
        .bInterfaceCount               = 2,
        .bFunctionClass                = 0x0e,
        .bFunctionSubClass             = 0x03,
        .bFunctionProtocol             = 0x00,
        .iFunction                     = STRING_PRODUCT,
        .nif                           = ARRAY_SIZE(desc_iface_pixpcam),
        .ifs                           = desc_iface_pixpcam,
    },
};

static const USBDescDevice desc_device_pixpcam = {
    .bcdUSB                        = 0x0200,
    .bDeviceClass                  = 0xef,
    .bDeviceSubClass               = 0x02,
    .bDeviceProtocol               = 0x01,
    .bMaxPacketSize0               = 64,
    .bNumConfigurations            = 1,
    .confs = (USBDescConfig[]) {
        {
            .bNumInterfaces        = 2,
            .bConfigurationValue   = 1,
            .bmAttributes          = USB_CFG_ATT_ONE | USB_CFG_ATT_SELFPOWER,
            .bMaxPower             = 0,
            .nif_groups            = ARRAY_SIZE(desc_assoc_pixpcam),
            .if_groups             = desc_assoc_pixpcam,
        },
    },
};

static const USBDesc desc_pixpcam = {
    .id = {
        .idVendor          = 0x0e0f,
        .idProduct         = 0x000b,
        .bcdDevice         = 0x0100,
        .iManufacturer     = STRING_MANUFACTURER,
        .iProduct          = STRING_PRODUCT,
        .iSerialNumber     = STRING_SERIALNUMBER,
    },
    .high = &desc_device_pixpcam,
    .str  = usb_pixpcam_stringtable,
};

static void put32(uint8_t *p, uint32_t v)
{
    p[0] = v; p[1] = v >> 8; p[2] = v >> 16; p[3] = v >> 24;
}

static uint32_t get32(const uint8_t *p)
{
    return p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24);
}

/* What the camera offers for a negotiation: the one format and frame, the interval asked for within bounds. */
static void usb_pixpcam_control_block(uint8_t *block, uint32_t interval)
{
    if (interval < CAM_INTERVAL_DEFAULT) {
        interval = CAM_INTERVAL_DEFAULT;
    }
    if (interval > CAM_INTERVAL_MAXIMUM) {
        interval = CAM_INTERVAL_MAXIMUM;
    }
    memset(block, 0, UVC_CONTROL_SIZE);
    block[2] = 1;                               /* bFormatIndex */
    block[3] = 1;                               /* bFrameIndex */
    put32(block + 4, interval);                 /* dwFrameInterval */
    put32(block + 18, CAM_FRAME_SIZE);          /* dwMaxVideoFrameSize */
    put32(block + 22, CAM_PACKET_SIZE);         /* dwMaxPayloadTransferSize */
}

/* The test picture, NV12: grey steps across, a bright bar that moves down, colour bands below. */
static void usb_pixpcam_draw(USBPixpCamState *s)
{
    uint8_t *y = s->frame;
    uint8_t *uv = s->frame + CAM_WIDTH * CAM_HEIGHT;
    unsigned bar = (s->number * 4) % CAM_HEIGHT;
    unsigned row, column;

    for (row = 0; row < CAM_HEIGHT; row++) {
        for (column = 0; column < CAM_WIDTH; column++) {
            uint8_t level = 16 + (column / 80) * 30;
            if (row >= bar && row < bar + 16) {
                level = 235;
            }
            if (row < 8 || row >= CAM_HEIGHT - 8 || column < 8 || column >= CAM_WIDTH - 8) {
                level = 235;
            }
            y[row * CAM_WIDTH + column] = level;
        }
    }
    for (row = 0; row < CAM_HEIGHT / 2; row++) {
        for (column = 0; column < CAM_WIDTH / 2; column++) {
            uint8_t u = 128, v = 128;
            if (row >= CAM_HEIGHT / 4) {
                switch (column / 80) {
                case 0: u = 84;  v = 255; break;        /* red */
                case 1: u = 43;  v = 21;  break;        /* green */
                case 2: u = 255; v = 107; break;        /* blue */
                default: u = 16; v = 146; break;        /* yellow */
                }
            }
            uv[row * CAM_WIDTH + column * 2] = u;
            uv[row * CAM_WIDTH + column * 2 + 1] = v;
        }
    }
}

static void usb_pixpcam_handle_control(USBDevice *dev, USBPacket *p, int request, int value, int index,
                                       int length, uint8_t *data)
{
    USBPixpCamState *s = USB_PIXPCAM(dev);
    int selector = value >> 8;
    int interface = index & 0xff;
    int code = request & 0xff;
    uint8_t *block;
    int ret;

    ret = usb_desc_handle_control(dev, p, request, value, index, length, data);
    if (ret >= 0) {
        return;
    }

    if (((request & 0xff00) == ClassInterfaceRequest || (request & 0xff00) == ClassInterfaceOutRequest) &&
        interface == 1 && (selector == UVC_VS_PROBE_CONTROL || selector == UVC_VS_COMMIT_CONTROL)) {

        block = selector == UVC_VS_PROBE_CONTROL ? s->probe : s->commit;
        if (s->debug) {
            fprintf(stderr, "usb-pixpcam: request %02x of %s, %d bytes\n", code,
                    selector == UVC_VS_PROBE_CONTROL ? "probe" : "commit", length);
        }
        switch (code) {
        case UVC_SET_CUR:
            if (length >= 8) {
                usb_pixpcam_control_block(block, get32(data + 4));
                if (selector == UVC_VS_COMMIT_CONTROL) {
                    s->interval = get32(block + 4);
                }
            }
            p->actual_length = length;
            return;
        case UVC_GET_CUR:
        case UVC_GET_MIN:
        case UVC_GET_MAX:
        case UVC_GET_DEF: {
            uint8_t answer[UVC_CONTROL_SIZE];

            memcpy(answer, block, UVC_CONTROL_SIZE);
            if (code == UVC_GET_MIN || code == UVC_GET_DEF) {
                usb_pixpcam_control_block(answer, CAM_INTERVAL_DEFAULT);
            } else if (code == UVC_GET_MAX) {
                usb_pixpcam_control_block(answer, CAM_INTERVAL_MAXIMUM);
            }
            if (length > UVC_CONTROL_SIZE) {
                length = UVC_CONTROL_SIZE;
            }
            memcpy(data, answer, length);
            p->actual_length = length;
            return;
        }
        case UVC_GET_LEN:
            data[0] = UVC_CONTROL_SIZE;
            data[1] = 0;
            p->actual_length = 2;
            return;
        case UVC_GET_INFO:
            data[0] = 0x03;
            p->actual_length = 1;
            return;
        }
    }

    if (s->debug) {
        fprintf(stderr, "usb-pixpcam: request %04x value %04x index %04x length %d refused\n", request, value,
                index, length);
    }
    p->status = USB_RET_STALL;
}

static void usb_pixpcam_set_interface(USBDevice *dev, int iface, int old, int value)
{
    USBPixpCamState *s = USB_PIXPCAM(dev);

    if (iface == 1) {
        s->altset = value;
        s->offset = CAM_FRAME_SIZE;
        s->next = qemu_clock_get_ns(QEMU_CLOCK_VIRTUAL);
        if (s->debug) {
            fprintf(stderr, "usb-pixpcam: alternate setting %d, %u packets so far\n", value, s->packets);
        }
    }
}

static void usb_pixpcam_handle_reset(USBDevice *dev)
{
    USBPixpCamState *s = USB_PIXPCAM(dev);

    s->altset = 0;
    s->interval = CAM_INTERVAL_DEFAULT;
    usb_pixpcam_control_block(s->probe, CAM_INTERVAL_DEFAULT);
    usb_pixpcam_control_block(s->commit, CAM_INTERVAL_DEFAULT);
}

static void usb_pixpcam_handle_data(USBDevice *dev, USBPacket *p)
{
    USBPixpCamState *s = USB_PIXPCAM(dev);
    uint8_t header[CAM_HEADER_SIZE];
    int64_t now = qemu_clock_get_ns(QEMU_CLOCK_VIRTUAL);
    uint32_t space;
    uint32_t piece;

    if (p->pid != USB_TOKEN_IN || p->ep->nr != 2 || s->altset != 1) {
        p->status = USB_RET_STALL;
        return;
    }

    s->packets++;
    if (s->offset >= CAM_FRAME_SIZE) {

        /* Between pictures the endpoint has nothing; the next is started when it is due. */
        if (now < s->next || p->iov.size <= CAM_HEADER_SIZE) {
            return;
        }
        s->next += (int64_t)s->interval * 100;
        if (s->next < now) {
            s->next = now;
        }
        s->number++;
        s->toggle ^= 1;
        s->offset = 0;
        usb_pixpcam_draw(s);
    }

    space = p->iov.size < CAM_PACKET_SIZE ? p->iov.size : CAM_PACKET_SIZE;
    if (space <= CAM_HEADER_SIZE) {
        return;
    }
    piece = CAM_FRAME_SIZE - s->offset;
    if (piece > space - CAM_HEADER_SIZE) {
        piece = space - CAM_HEADER_SIZE;
    }

    /* The payload header: its length; end of header, a presentation time, a source clock, the frame toggle. */
    memset(header, 0, sizeof(header));
    header[0] = CAM_HEADER_SIZE;
    header[1] = 0x80 | 0x08 | 0x04 | s->toggle;
    if (s->offset + piece >= CAM_FRAME_SIZE) {
        header[1] |= 0x02;
    }
    put32(header + 2, s->number * 3000);
    put32(header + 6, (uint32_t)(now / 1000));
    usb_packet_copy(p, header, CAM_HEADER_SIZE);
    usb_packet_copy(p, s->frame + s->offset, piece);
    s->offset += piece;
}

static void usb_pixpcam_realize(USBDevice *dev, Error **errp)
{
    USBPixpCamState *s = USB_PIXPCAM(dev);

    dev->usb_desc = &desc_pixpcam;
    usb_desc_create_serial(dev);
    usb_desc_init(dev);
    s->frame = g_malloc0(CAM_FRAME_SIZE);
    s->offset = CAM_FRAME_SIZE;
    usb_pixpcam_handle_reset(dev);
}

static void usb_pixpcam_unrealize(USBDevice *dev)
{
    USBPixpCamState *s = USB_PIXPCAM(dev);

    g_free(s->frame);
}

static const VMStateDescription vmstate_usb_pixpcam = {
    .name = TYPE_USB_PIXPCAM,
    .unmigratable = 1,
};

static const Property usb_pixpcam_properties[] = {
    DEFINE_PROP_UINT32("debug", USBPixpCamState, debug, 0),
};

static void usb_pixpcam_class_init(ObjectClass *klass, const void *data)
{
    DeviceClass *dc = DEVICE_CLASS(klass);
    USBDeviceClass *k = USB_DEVICE_CLASS(klass);

    dc->vmsd          = &vmstate_usb_pixpcam;
    device_class_set_props(dc, usb_pixpcam_properties);
    set_bit(DEVICE_CATEGORY_MISC, dc->categories);
    k->product_desc   = "USB video class test camera";
    k->realize        = usb_pixpcam_realize;
    k->unrealize      = usb_pixpcam_unrealize;
    k->handle_attach  = usb_desc_attach;
    k->handle_reset   = usb_pixpcam_handle_reset;
    k->handle_control = usb_pixpcam_handle_control;
    k->handle_data    = usb_pixpcam_handle_data;
    k->set_interface  = usb_pixpcam_set_interface;
}

static const TypeInfo usb_pixpcam_info = {
    .name          = TYPE_USB_PIXPCAM,
    .parent        = TYPE_USB_DEVICE,
    .instance_size = sizeof(USBPixpCamState),
    .class_init    = usb_pixpcam_class_init,
};

static void usb_pixpcam_register_types(void)
{
    type_register_static(&usb_pixpcam_info);
}

type_init(usb_pixpcam_register_types)
