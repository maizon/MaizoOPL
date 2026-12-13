#include "types.h"
#include "loadcore.h"
#include "stdio.h"
#include "sifrpc.h"
#include "sysclib.h"
#include "usbd.h"
#include "usbd_macro.h"
#include "thbase.h"
#include "intrman.h"
#include "thsemap.h"
#include "ds34usb.h"
#include "../../ee_core/include/maizo_igr_input.h"
#include "maizotwin.h"
#include "maizohid.h"
#include "maizohid_usb.h"
#include "maizo_input_decode.h"
#include "maizox360_usb.h"
#include "sys_utils.h"
#include "padmacro.h"

// #define DPRINTF(x...) printf(x)
#define DPRINTF(x...)

#define REQ_USB_OUT (USB_DIR_OUT | USB_TYPE_CLASS | USB_RECIP_INTERFACE)
#define REQ_USB_IN  (USB_DIR_IN | USB_TYPE_CLASS | USB_RECIP_INTERFACE)

#define MAX_PADS 4

static u8 output_01_report[] =
    {
        0x00,
        0x00, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x00,
        0x02,
        0xff, 0x27, 0x10, 0x00, 0x32,
        0xff, 0x27, 0x10, 0x00, 0x32,
        0xff, 0x27, 0x10, 0x00, 0x32,
        0xff, 0x27, 0x10, 0x00, 0x32,
        0x00, 0x00, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x00};

static u8 led_patterns[][2] =
    {
        {0x1C, 0x02},
        {0x1A, 0x04},
        {0x16, 0x08},
        {0x0E, 0x10},
};

static u8 power_level[] =
    {
        0x00, 0x00, 0x02, 0x06, 0x0E, 0x1E};

static u8 rgbled_patterns[][2][3] =
    {
        {{0x00, 0x00, 0x10}, {0x00, 0x00, 0x7F}}, // light blue/blue
        {{0x00, 0x10, 0x00}, {0x00, 0x7F, 0x00}}, // light green/green
        {{0x10, 0x10, 0x00}, {0x7F, 0x7F, 0x00}}, // light yellow/yellow
        {{0x00, 0x10, 0x10}, {0x00, 0x7F, 0x7F}}, // light cyan/cyan
};

static u8 usb_buf[MAX_BUFFER_SIZE + 32] __attribute((aligned(4))) = {0};

int usb_probe(int devId);
int usb_connect(int devId);
int usb_disconnect(int devId);

static void usb_release(int pad);
static void usb_config_set(int result, int count, void *arg);

UsbDriver usb_driver = {NULL, NULL, "ds34usb", usb_probe, usb_connect, usb_disconnect};

static void DS3USB_init(int pad);
static void readReport(u8 *data, int bytes, int pad);
static void usb_hid_descriptor_cb(int resultCode, int bytes, void *arg);
static void maizo_keyboard_configured(int resultCode, int bytes, void *arg);
static u8 maizo_hid_descriptor[MAX_PADS][MAIZOHID_MAX_DESCRIPTOR] __attribute__((aligned(4)));
static int LEDRumble(u8 *led, u8 lrum, u8 rrum, int pad);

ds34usb_device ds34pad[MAX_PADS];

/* One 0810:0001 USB receiver exposes two pads by report ID 0x01/0x02.
 * Only the root owns the USB endpoints. Both logical slots share its lock. */
static int twin_root = -1;
static int twin_slots[2] = {-1, -1};

/* USB interrupt-IN reports must not stall the SIO2 gamepad command handler.
 * An IOP worker keeps one URB in flight per connected HID receiver and
 * publishes the latest completed snapshot; DS3/DS4 keep their established
 * synchronous path for compatibility. */
#define HID_STREAM_POLL_US 1000
static volatile u8 hid_stream_state[MAX_PADS]; /* 0=idle, 1=inflight, 2=complete */
static volatile int hid_stream_result[MAX_PADS], hid_stream_bytes[MAX_PADS];
static volatile unsigned int hid_stream_generation[MAX_PADS];
static u16 hid_pending[MAX_PADS];
static unsigned char maizoProfiles[MAIZO_PROFILE_SIZE];
static int maizoProfilesLoaded;
static int maizoIgrStreamSony;
static int mzSonyStream(int type)
{
    return maizoIgrStreamSony && (type == DS3 || type == DS4);
}
void ds34usb_set_profiles(const unsigned char *profiles)
{
    mips_memcpy(maizoProfiles, profiles, MAIZO_PROFILE_SIZE);
    maizoSanitizeProfiles(maizoProfiles);
    maizoProfilesLoaded = 1;
}
static u8 hid_stream_buffers[MAX_PADS][MAX_BUFFER_SIZE] __attribute__((aligned(4)));
static volatile int hid_stream_stop;
static int hid_stream_thread_id = -1;
static void hid_stream_thread(void *arg);
static void hid_stream_callback(int result, int bytes, void *arg);


int usb_probe(int devId)
{
    UsbDeviceDescriptor *device = NULL;

    DPRINTF("DS34USB: probe: devId=%i\n", devId);

    device = (UsbDeviceDescriptor *)UsbGetDeviceStaticDescriptor(devId, NULL, USB_DT_DEVICE);
    if (device == NULL) {
        DPRINTF("DS34USB: Error - Couldn't get device descriptor\n");
        return 0;
    }

    if (maizox360_find_input(devId, device)) {
        return 1;
    }

    if (device->idVendor == MAIZOHID_VID && device->idProduct == MAIZOHID_PID)
        return 1;
    if (device->idVendor == MAIZOTWIN_VID && device->idProduct == MAIZOTWIN_PID)
        return 1;

    if (device->idVendor == SONY_VID && (device->idProduct == GUITAR_HERO_PS3_PID || device->idProduct == ROCK_BAND_PS3_PID)) {
        return 1;
    }

    if (device->idVendor == DS34_VID && (device->idProduct == DS3_PID || device->idProduct == DS4_PID || device->idProduct == DS4_PID_SLIM))
        return 1;

    /* A valid HID gamepad interface is not restricted to one VID/PID. */
    return maizohid_find_interface(devId, NULL, NULL) || maizoKeyboardFind(devId, NULL, NULL);
}

int usb_connect(int devId)
{
    int pad, epCount, second;
    UsbDeviceDescriptor *device;
    UsbConfigDescriptor *config;
    UsbInterfaceDescriptor *interface;
    UsbEndpointDescriptor *endpoint;
    UsbInterfaceDescriptor *hid_interface = NULL;
    UsbEndpointDescriptor *hid_endpoint = NULL;
    int generic_hid, keyboard;

    DPRINTF("DS34USB: connect: devId=%i\n", devId);

    for (pad = 0; pad < MAX_PADS; pad++) {
        if (ds34pad[pad].devId == -1 && ds34pad[pad].enabled)
            break;
    }

    if (pad >= MAX_PADS) {
        DPRINTF("DS34USB: Error - only %d device allowed !\n", MAX_PADS);
        return 1;
    }

    PollSema(ds34pad[pad].sema);

    ds34pad[pad].devId = devId;

    ds34pad[pad].status = DS34USB_STATE_AUTHORIZED;

    ds34pad[pad].controlEndp = UsbOpenEndpoint(devId, NULL);

    device = (UsbDeviceDescriptor *)UsbGetDeviceStaticDescriptor(devId, NULL, USB_DT_DEVICE);
    config = (UsbConfigDescriptor *)UsbGetDeviceStaticDescriptor(devId, device, USB_DT_CONFIG);
    if (!device || !config) {
        usb_release(pad);
        return 1;
    }
    interface = (UsbInterfaceDescriptor *)((char *)config + config->bLength);
    generic_hid = maizohid_find_interface(devId, &hid_interface, &hid_endpoint);
    {
        UsbInterfaceDescriptor *key_interface = NULL;
        UsbEndpointDescriptor *key_endpoint = NULL;
        keyboard = maizoKeyboardFind(devId, &key_interface, &key_endpoint) &&
                   (!generic_hid || key_interface->bInterfaceNumber < hid_interface->bInterfaceNumber);
        if (keyboard) {
            hid_interface = key_interface;
            hid_endpoint = key_endpoint;
        }
    }

    endpoint = maizox360_find_input(devId, device);
    if (endpoint) {
        ds34pad[pad].type = MAIZOX360;
        ds34pad[pad].hid_packet_size = endpoint->wMaxPacketSizeLB;
        hid_endpoint = endpoint;
        epCount = 0;
    } else if (device->idVendor == MAIZOTWIN_VID && device->idProduct == MAIZOTWIN_PID) {
        if (twin_root >= 0 || interface->bInterfaceClass != 0x03 ||
            interface->bNumEndpoints == 0) {
            usb_release(pad);
            return 1;
        }
        ds34pad[pad].type = TWINHID;
        twin_root = pad;
        twin_slots[0] = pad;
        twin_slots[1] = -1;

        /* Reserve one extra logical player slot for the shared endpoint.
         * There is exactly one USB interface, not a second USB device. */
        for (second = 0; second < MAX_PADS; second++) {
            if (second != pad && ds34pad[second].enabled &&
                ds34pad[second].devId == -1) {
                twin_slots[1] = second;
                ds34pad[second].devId = devId;
                ds34pad[second].type = TWINHID;
                ds34pad[second].status = DS34USB_STATE_AUTHORIZED | DS34USB_STATE_CONNECTED;
                ds34pad[second].analog_btn = 1;
                break;
            }
        }
        epCount = interface->bNumEndpoints - 1;
    } else if (keyboard) {
        ds34pad[pad].type = MAIZO_KEYBOARD;
        ds34pad[pad].hid_interface = hid_interface->bInterfaceNumber;
        epCount = 0;
    } else if (generic_hid &&
               !(device->idVendor == DS34_VID &&
                 (device->idProduct == DS3_PID || device->idProduct == DS4_PID ||
                  device->idProduct == DS4_PID_SLIM)) &&
               !(device->idVendor == SONY_VID &&
                 (device->idProduct == GUITAR_HERO_PS3_PID ||
                  device->idProduct == ROCK_BAND_PS3_PID))) {
        ds34pad[pad].type = MAIZOHID;
        ds34pad[pad].hid_interface = hid_interface->bInterfaceNumber;
        epCount = 0;
    } else if (device->idProduct == DS3_PID) {
        ds34pad[pad].type = DS3;
        epCount = interface->bNumEndpoints - 1;
    } else if (device->idProduct == GUITAR_HERO_PS3_PID) {
        ds34pad[pad].type = GUITAR_GH;
        epCount = interface->bNumEndpoints - 1;
    } else if (device->idProduct == ROCK_BAND_PS3_PID) {
        ds34pad[pad].type = GUITAR_RB;
        epCount = interface->bNumEndpoints - 1;
    } else {
        ds34pad[pad].type = DS4;
        epCount = 20; // ds4 v2 returns interface->bNumEndpoints as 0
    }

    endpoint = (ds34pad[pad].type == MAIZOHID || ds34pad[pad].type == MAIZOX360 || ds34pad[pad].type == MAIZO_KEYBOARD) ?
                   hid_endpoint :
                   (UsbEndpointDescriptor *)UsbGetDeviceStaticDescriptor(devId, NULL, USB_DT_ENDPOINT);

    do {
        if (endpoint->bmAttributes == USB_ENDPOINT_XFER_INT) {
            if ((endpoint->bEndpointAddress & USB_ENDPOINT_DIR_MASK) == USB_DIR_IN && ds34pad[pad].interruptEndp < 0) {
                ds34pad[pad].interruptEndp = UsbOpenEndpointAligned(devId, endpoint);
                if (ds34pad[pad].type == TWINHID) {
                    ds34pad[pad].hid_packet_size = MAIZOTWIN_PACKET;
                } else if (ds34pad[pad].type == MAIZOHID || ds34pad[pad].type == MAIZO_KEYBOARD) {
                    unsigned int packet = ((unsigned int)endpoint->wMaxPacketSizeHB << 8) | endpoint->wMaxPacketSizeLB;
                    /* Low-speed HID often uses 8-byte reports: requesting 64
                     * bytes can require eight polls or never complete. */
                    ds34pad[pad].hid_packet_size = (packet > 0 && packet <= MAX_BUFFER_SIZE) ? packet : MAX_BUFFER_SIZE;
                }
                DPRINTF("DS34USB: register Event endpoint id =%i addr=%02X packetSize=%i\n", ds34pad[pad].interruptEndp, endpoint->bEndpointAddress, (unsigned short int)endpoint->wMaxPacketSizeHB << 8 | endpoint->wMaxPacketSizeLB);
            }
            if ((endpoint->bEndpointAddress & USB_ENDPOINT_DIR_MASK) == USB_DIR_OUT && ds34pad[pad].outEndp < 0) {
                ds34pad[pad].outEndp = UsbOpenEndpointAligned(devId, endpoint);
                DPRINTF("DS34USB: register Output endpoint id =%i addr=%02X packetSize=%i\n", ds34pad[pad].outEndp, endpoint->bEndpointAddress, (unsigned short int)endpoint->wMaxPacketSizeHB << 8 | endpoint->wMaxPacketSizeLB);
            }
        }

        endpoint = (UsbEndpointDescriptor *)((char *)endpoint + endpoint->bLength);

    } while (epCount--);

    /* HID gamepads may have only an interrupt-IN endpoint. */
    if (ds34pad[pad].interruptEndp < 0 ||
        ((ds34pad[pad].type != MAIZOHID && ds34pad[pad].type != TWINHID && ds34pad[pad].type != MAIZOX360 && ds34pad[pad].type != MAIZO_KEYBOARD) &&
         ds34pad[pad].outEndp < 0)) {
        usb_release(pad);
        return 1;
    }

    ds34pad[pad].status |= DS34USB_STATE_CONNECTED;

    UsbSetDeviceConfiguration(ds34pad[pad].controlEndp, config->bConfigurationValue, usb_config_set, (void *)pad);
    SignalSema(ds34pad[pad].sema);

    return 0;
}

int usb_disconnect(int devId)
{
    u8 pad;

    DPRINTF("DS34USB: disconnect: devId=%i\n", devId);

    for (pad = 0; pad < MAX_PADS; pad++) {
        if (ds34pad[pad].devId == devId)
            break;
    }

    if (pad < MAX_PADS)
        usb_release(pad);

    return 0;
}

static void usb_release(int pad)
{
    int oldstate;
    /* Stale in-flight callbacks cannot publish into a replacement device's
     * snapshot after a disconnect. */
    CpuSuspendIntr(&oldstate);
    hid_stream_generation[pad]++;
    hid_stream_state[pad] = 0;
    hid_pending[pad] = 0;
    ds34pad[pad].ds2.nButtonState = 0xffff;
    mips_memset(&ds34pad[pad].data[2], 0x7f, 4);
    mips_memset(&ds34pad[pad].data[6], 0, 12);
    CpuResumeIntr(oldstate);
    if (pad == twin_root) {
        int secondary = twin_slots[1];
        twin_root = -1;
        twin_slots[0] = twin_slots[1] = -1;
        if (secondary >= 0 && secondary != pad)
            usb_release(secondary);
    }
    PollSema(ds34pad[pad].sema);

    if (ds34pad[pad].interruptEndp >= 0)
        UsbCloseEndpoint(ds34pad[pad].interruptEndp);

    if (ds34pad[pad].outEndp >= 0)
        UsbCloseEndpoint(ds34pad[pad].outEndp);

    ds34pad[pad].controlEndp = -1;
    ds34pad[pad].interruptEndp = -1;
    ds34pad[pad].outEndp = -1;
    ds34pad[pad].devId = -1;
    ds34pad[pad].hid_packet_size = 0;
    mips_memset(&ds34pad[pad].hid_layout, 0, sizeof(ds34pad[pad].hid_layout));
    ds34pad[pad].status = DS34USB_STATE_DISCONNECTED;

    SignalSema(ds34pad[pad].sema);
}

static int usb_resulCode;
static int usb_rx_bytes;

static void usb_data_cb(int resultCode, int bytes, void *arg)
{
    int pad = (int)arg;

    // DPRINTF("DS34USB: usb_data_cb: res %d, bytes %d, arg %p \n", resultCode, bytes, arg);

    usb_resulCode = resultCode;
    usb_rx_bytes = bytes;

    SignalSema(ds34pad[pad].sema);
}

static void usb_cmd_cb(int resultCode, int bytes, void *arg)
{
    int pad = (int)arg;

    // DPRINTF("DS34USB: usb_cmd_cb: res %d, bytes %d, arg %p \n", resultCode, bytes, arg);

    SignalSema(ds34pad[pad].cmd_sema);
}

static void usb_config_set(int result, int count, void *arg)
{
    int pad = (int)arg;
    u8 led[4] = {0, 0, 0, 0};
    int ret;

    PollSema(ds34pad[pad].sema);

    if (result != USB_RC_OK) {
        SignalSema(ds34pad[pad].sema);
        return;
    }
    ds34pad[pad].status |= DS34USB_STATE_CONFIGURED;

    if (ds34pad[pad].type == MAIZO_KEYBOARD) {
        ret = UsbControlTransfer(ds34pad[pad].controlEndp, USB_DIR_OUT | USB_TYPE_CLASS | USB_RECIP_INTERFACE,
                                 0x0b, 0, ds34pad[pad].hid_interface, 0, NULL,
                                 maizo_keyboard_configured, (void *)pad);
        (void)ret;
        SignalSema(ds34pad[pad].sema);
        return;
    }

    if (ds34pad[pad].type == MAIZOX360) {
        ds34pad[pad].status |= DS34USB_STATE_RUNNING;
        ds34pad[pad].analog_btn = 1;
        SignalSema(ds34pad[pad].sema);
        return;
    }

    if (ds34pad[pad].type == TWINHID) {
        ds34pad[pad].status |= DS34USB_STATE_RUNNING;
        ds34pad[pad].analog_btn = 1;
        if (twin_slots[1] >= 0) {
            ds34pad[twin_slots[1]].status |= DS34USB_STATE_CONFIGURED | DS34USB_STATE_RUNNING;
            ds34pad[twin_slots[1]].analog_btn = 1;
        }
        SignalSema(ds34pad[pad].sema);
        return;
    }

    if (ds34pad[pad].type == MAIZOHID) {
        /* Obtain actual HID report layout. Identical VID/PID can vary. */
        unsigned int descriptor_len =
            maizohid_report_length(ds34pad[pad].devId, ds34pad[pad].hid_interface);
        ret = UsbControlTransfer(ds34pad[pad].controlEndp,
                                 USB_DIR_IN | USB_RECIP_INTERFACE,
                                 0x06 /* GET_DESCRIPTOR */, 0x2200,
                                 ds34pad[pad].hid_interface, descriptor_len,
                                 maizo_hid_descriptor[pad], usb_hid_descriptor_cb, (void *)pad);
        if (ret != USB_RC_OK)
            DPRINTF("MAIZOHID: report descriptor request failed %d\n", ret);
        SignalSema(ds34pad[pad].sema);
        return;
    }

    if (ds34pad[pad].type == DS3) {
        DS3USB_init(pad);
        DelayThread(10000);
        led[0] = led_patterns[pad][1];
        led[3] = 0;
    } else if (ds34pad[pad].type == DS4) {
        led[0] = rgbled_patterns[pad][1][0];
        led[1] = rgbled_patterns[pad][1][1];
        led[2] = rgbled_patterns[pad][1][2];
        led[3] = 0;
    }

    LEDRumble(led, 0, 0, pad);

    ds34pad[pad].status |= DS34USB_STATE_RUNNING;

    SignalSema(ds34pad[pad].sema);
}

static void maizo_keyboard_configured(int resultCode, int bytes, void *arg)
{
    int pad = (int)arg;
    (void)bytes;
    if (pad < 0 || pad >= MAX_PADS || ds34pad[pad].type != MAIZO_KEYBOARD ||
        ds34pad[pad].devId < 0)
        return;
    if (resultCode == USB_RC_OK) {
        ds34pad[pad].status |= DS34USB_STATE_RUNNING;
        ds34pad[pad].analog_btn = 1;
    }
}

static void usb_hid_descriptor_cb(int resultCode, int bytes, void *arg)
{
    int pad = (int)arg;

    if (pad < 0 || pad >= MAX_PADS || ds34pad[pad].type != MAIZOHID ||
        ds34pad[pad].devId < 0)
        return;

    if (resultCode == USB_RC_OK && bytes > 0 &&
        maizohid_parse(&ds34pad[pad].hid_layout, maizo_hid_descriptor[pad], bytes) &&
        ds34pad[pad].hid_layout.report_bits <= ds34pad[pad].hid_packet_size * 8) {
        ds34pad[pad].analog_btn = 1;
        ds34pad[pad].status |= DS34USB_STATE_RUNNING;
        DPRINTF("MAIZOHID: report descriptor parsed, port %d ready\n", pad);
    } else {
        ds34pad[pad].status &= ~DS34USB_STATE_RUNNING;
        DPRINTF("MAIZOHID: unsupported HID report descriptor (%d, %d bytes)\n",
                resultCode, bytes);
    }
}

static void DS3USB_init(int pad)
{
    usb_buf[0] = 0x42;
    usb_buf[1] = 0x0c;
    usb_buf[2] = 0x00;
    usb_buf[3] = 0x00;

    UsbControlTransfer(ds34pad[pad].controlEndp, REQ_USB_OUT, USB_REQ_SET_REPORT, (HID_USB_GET_REPORT_FEATURE << 8) | 0xF4, 0, 4, usb_buf, NULL, NULL);
}

#define MAX_DELAY 10

static void readReport(u8 *data, int bytes, int pad_idx)
{
    ds34usb_device *pad = &ds34pad[pad_idx];

    if (ds34pad[pad_idx].type == MAIZO_KEYBOARD) {
        u16 oldButtons = ds34pad[pad_idx].ds2.nButtonState;
        if (maizoDecodeKeyboard(&ds34pad[pad_idx].ds2, data, bytes, maizoProfiles)) {
            hid_pending[pad_idx] |= maizohid_press_edges(oldButtons, ds34pad[pad_idx].ds2.nButtonState);
        }
        return;
    }
    if (ds34pad[pad_idx].type == MAIZOX360) {
        u16 oldButtons = ds34pad[pad_idx].ds2.nButtonState;
        if (maizox360_decode(data, bytes, &ds34pad[pad_idx].ds2)) {
            hid_pending[pad_idx] |=
                maizohid_press_edges(oldButtons, ds34pad[pad_idx].ds2.nButtonState);
        }
        return;
    }
    if (pad->type == TWINHID) {
        int player = (bytes >= MAIZOTWIN_PACKET && data[0] >= 1 && data[0] <= 2) ?
                         twin_slots[data[0] - 1] :
                         -1;
        if (player >= 0) {
            u16 oldButtons = ds34pad[player].ds2.nButtonState;
            if (maizotwin_decode(data, bytes, &ds34pad[player].ds2))
                hid_pending[player] |=
                    maizohid_press_edges(oldButtons, ds34pad[player].ds2.nButtonState);
        }
        return;
    }
    if (pad->type == MAIZOHID) {
        u16 oldButtons = pad->ds2.nButtonState;
        if (maizohid_decode(&pad->hid_layout, data, bytes, &pad->ds2)) {
            maizoRemapHid(&pad->ds2, maizoProfiles);
            hid_pending[pad_idx] |=
                maizohid_press_edges(oldButtons, pad->ds2.nButtonState);
        } else
            DPRINTF("MAIZOHID: ignored short / unrecognized input report\n");
        return;
    }
    if (pad->type == GUITAR_GH || pad->type == GUITAR_RB) {
        struct ds3guitarreport *report;

        report = (struct ds3guitarreport *)data;

        translate_pad_guitar(report, &pad->ds2, pad->type == GUITAR_GH);
        padMacroPerform(&pad->ds2, report->PSButton);
    }
    if (data[0]) {

        if (pad->type == DS3) {
            struct ds3report *report;

            report = (struct ds3report *)&data[2];

            if (report->RightStickX == 0 && report->RightStickY == 0) // ledrumble cmd causes null report sometime
                return;

            pad->data[0] = ~report->ButtonStateL;
            pad->data[1] = ~report->ButtonStateH;

            translate_pad_ds3(report, &pad->ds2, 0);
            padMacroPerform(&pad->ds2, report->PSButton);
            if (report->PSButton) {                                    // display battery level
                if (report->Select && (pad->btn_delay == MAX_DELAY)) { // PS + SELECT
                    if (pad->analog_btn < 2)                           // unlocked mode
                        pad->analog_btn = !pad->analog_btn;

                    pad->oldled[0] = led_patterns[pad_idx][(pad->analog_btn & 1)];
                    pad->btn_delay = 1;
                } else {
                    if (report->Power <= 0x05)
                        pad->oldled[0] = power_level[report->Power];

                    if (pad->btn_delay < MAX_DELAY)
                        pad->btn_delay++;
                }
            } else {
                pad->oldled[0] = led_patterns[pad_idx][(pad->analog_btn & 1)];

                if (pad->btn_delay > 0)
                    pad->btn_delay--;
            }

            if (report->Power == 0xEE) // charging
                pad->oldled[3] = 1;
            else
                pad->oldled[3] = 0;

        } else if (pad->type == DS4) {
            struct ds4report *report;
            report = (struct ds4report *)data;
            translate_pad_ds4(report, &pad->ds2, 1);
            padMacroPerform(&pad->ds2, report->PSButton);

            if (report->PSButton) {                                   // display battery level
                if (report->Share && (pad->btn_delay == MAX_DELAY)) { // PS + Share
                    if (pad->analog_btn < 2)                          // unlocked mode
                        pad->analog_btn = !pad->analog_btn;

                    pad->oldled[0] = rgbled_patterns[pad_idx][(pad->analog_btn & 1)][0];
                    pad->oldled[1] = rgbled_patterns[pad_idx][(pad->analog_btn & 1)][1];
                    pad->oldled[2] = rgbled_patterns[pad_idx][(pad->analog_btn & 1)][2];
                    pad->btn_delay = 1;
                } else {
                    pad->oldled[0] = report->Battery;
                    pad->oldled[1] = 0;
                    pad->oldled[2] = 0;

                    if (pad->btn_delay < MAX_DELAY)
                        pad->btn_delay++;
                }
            } else {
                pad->oldled[0] = rgbled_patterns[pad_idx][(pad->analog_btn & 1)][0];
                pad->oldled[1] = rgbled_patterns[pad_idx][(pad->analog_btn & 1)][1];
                pad->oldled[2] = rgbled_patterns[pad_idx][(pad->analog_btn & 1)][2];

                if (pad->btn_delay > 0)
                    pad->btn_delay--;
            }

            if (report->Power != 0xB && report->Usb_plugged) // charging
                pad->oldled[3] = 1;
            else
                pad->oldled[3] = 0;
        }
        if (pad->btn_delay > 0) {
            pad->update_rum = 1;
        }
    }
}

static int LEDRumble(u8 *led, u8 lrum, u8 rrum, int pad)
{
    int ret = 0;

    if (ds34pad[pad].type == MAIZOHID || ds34pad[pad].type == MAIZOX360 || ds34pad[pad].type == MAIZO_KEYBOARD)
        return USB_RC_OK; /* No undocumented output/rumble commands. */

    PollSema(ds34pad[pad].cmd_sema);

    mips_memset(usb_buf, 0, sizeof(usb_buf));

    if (ds34pad[pad].type == DS3) {
        mips_memcpy(usb_buf, output_01_report, sizeof(output_01_report));

        usb_buf[1] = 0xFE; // rt
        usb_buf[2] = rrum; // rp
        usb_buf[3] = 0xFE; // lt
        usb_buf[4] = lrum; // lp

        usb_buf[9] = led[0] & 0x7F; // LED Conf

        if (led[3]) // means charging, so blink
        {
            usb_buf[13] = 0x32;
            usb_buf[18] = 0x32;
            usb_buf[23] = 0x32;
            usb_buf[28] = 0x32;
        }

        ret = UsbControlTransfer(ds34pad[pad].controlEndp, REQ_USB_OUT, USB_REQ_SET_REPORT, (HID_USB_SET_REPORT_OUTPUT << 8) | 0x01, 0, sizeof(output_01_report), usb_buf, usb_cmd_cb, (void *)pad);
    } else if (ds34pad[pad].type == DS4) {
        usb_buf[0] = 0x05;
        usb_buf[1] = 0xFF;

        usb_buf[4] = rrum * 255; // ds4 has full control
        usb_buf[5] = lrum;

        usb_buf[6] = led[0]; // r
        usb_buf[7] = led[1]; // g
        usb_buf[8] = led[2]; // b

        if (led[3]) // means charging, so blink
        {
            usb_buf[9] = 0x80;  // Time to flash bright (255 = 2.5 seconds)
            usb_buf[10] = 0x80; // Time to flash dark (255 = 2.5 seconds)
        }

        ret = UsbInterruptTransfer(ds34pad[pad].outEndp, usb_buf, 32, usb_cmd_cb, (void *)pad);
    }

    ds34pad[pad].oldled[0] = led[0];
    ds34pad[pad].oldled[1] = led[1];
    ds34pad[pad].oldled[2] = led[2];
    ds34pad[pad].oldled[3] = led[3];

    return ret;
}

/* A callback only records completion; it never decodes and never submits
 * another request from USBD callback context. */
static void hid_stream_callback(int result, int bytes, void *arg)
{
    unsigned int token = (unsigned int)arg;
    int port = token & (MAX_PADS - 1);
    if ((token >> 2) != hid_stream_generation[port])
        return;
    hid_stream_result[port] = result;
    hid_stream_bytes[port] = bytes;
    hid_stream_state[port] = 2;
}

static void hid_stream_thread(void *arg)
{
    int pad;
    (void)arg;
    while (!hid_stream_stop) {
        for (pad = 0; pad < MAX_PADS; pad++) {
            ds34usb_device *device = &ds34pad[pad];
            unsigned int token;
            int ret, oldstate, bytes;
            if (!device->enabled || device->devId < 0 ||
                device->interruptEndp < 0 ||
                !(device->status & DS34USB_STATE_RUNNING) ||
                (device->type != MAIZOHID && device->type != TWINHID && device->type != MAIZOX360 && device->type != MAIZO_KEYBOARD && !mzSonyStream(device->type)) ||
                (device->type == TWINHID && pad != twin_root))
                continue;

            if (hid_stream_state[pad] == 2) {
                bytes = hid_stream_bytes[pad];
                /* Decode the completed report before submitting another one,
                 * so its input buffer is never overwritten concurrently. */
                if (hid_stream_result[pad] == USB_RC_OK &&
                    bytes > 0 && bytes <= MAX_BUFFER_SIZE &&
                    (device->type != DS3 || bytes >= (int)sizeof(struct ds3report) + 2) &&
                    (device->type != DS4 || bytes >= (int)sizeof(struct ds4report))) {
                    CpuSuspendIntr(&oldstate);
                    u16 oldButtons = device->ds2.nButtonState;
                    readReport(hid_stream_buffers[pad], bytes, pad);
                    if (mzSonyStream(device->type))
                        hid_pending[pad] |= maizohid_press_edges(oldButtons, device->ds2.nButtonState);
                    CpuResumeIntr(oldstate);
                }
                hid_stream_state[pad] = 0;
            }
            if (hid_stream_state[pad] != 0)
                continue;

            /* No dynamic allocation, no waiting on a USB transaction in
             * pademu_cmd and one persistent endpoint per controller. */
            token = (hid_stream_generation[pad] << 2) | (unsigned int)pad;
            hid_stream_state[pad] = 1;
            ret = UsbInterruptTransfer(device->interruptEndp,
                                       hid_stream_buffers[pad],
                                       mzSonyStream(device->type) ? MAX_BUFFER_SIZE : device->hid_packet_size,
                                       hid_stream_callback, (void *)token);
            if (ret != USB_RC_OK)
                hid_stream_state[pad] = 0;
        }
        DelayThread(HID_STREAM_POLL_US);
    }
}

static unsigned int timeout(void *arg)
{
    int sema = (int)arg;
    iSignalSema(sema);
    return 0;
}

static void TransferWait(int sema)
{
    iop_sys_clock_t cmd_timeout;

    cmd_timeout.lo = 200000;
    cmd_timeout.hi = 0;

    if (SetAlarm(&cmd_timeout, timeout, (void *)sema) == 0) {
        WaitSema(sema);
        CancelAlarm(timeout, NULL);
    }
}

void ds34usb_set_rumble(u8 lrum, u8 rrum, int port)
{
    if (port < 0 || port >= MAX_PADS ||
        ds34pad[port].type == MAIZOHID || ds34pad[port].type == TWINHID ||
        ds34pad[port].type == MAIZOX360 || ds34pad[port].type == MAIZO_KEYBOARD)
        return; /* These receivers have no verified output protocol. */
    WaitSema(ds34pad[port].sema);

    ds34pad[port].update_rum = 1;
    ds34pad[port].lrum = lrum;
    ds34pad[port].rrum = rrum;

    SignalSema(ds34pad[port].sema);
}

/* Atomic one-shot edges: retain a press observed between two calls
 * to PAD_GET_DATA, then release normally on the following game poll. */
static void hid_copy_snapshot(void *dst, int size, int port)
{
    struct ds2report report;
    mips_memcpy(&report, ds34pad[port].data, sizeof(report));
    maizohid_apply_press(&report, hid_pending[port]);
    hid_pending[port] = 0;
    mips_memcpy(dst, &report, size);
}

/* Non-destructive copy, no URB or game latch consumption. */
int ds34usb_igr_snapshot(int port, u16 *keys)
{
    int old, ok;
    CpuSuspendIntr(&old);
    ok = hid_stream_thread_id > 0 && ds34pad[port].enabled && (ds34pad[port].status & DS34USB_STATE_RUNNING) &&
         (ds34pad[port].type == MAIZOHID || ds34pad[port].type == TWINHID ||
          ds34pad[port].type == MAIZOX360 || ds34pad[port].type == MAIZO_KEYBOARD || mzSonyStream(ds34pad[port].type));
    if (ok)
        *keys = (u16)mzPadMenuAnalog((u16) ~(ds34pad[port].data[0] | ds34pad[port].data[1] << 8),
                                     ds34pad[port].data[4], ds34pad[port].data[5]);
    CpuResumeIntr(old);
    return ok;
}
int ds34usb_get_data(u8 *dst, int size, int port)
{
    int ret = 0;
    int cmdret;

    if (port < 0 || port >= MAX_PADS || size < 0 || size > 18)
        return 0;

    int reader = (ds34pad[port].type == TWINHID && twin_root >= 0) ?
                     twin_root :
                     port;

    /* Cached HID snapshot: O(18 bytes), no 200 ms USB alarm/transaction on
     * the SIO2 game's critical path. Release and press states are both
     * decoded by the background USB worker. */
    if (hid_stream_thread_id > 0 &&
        (ds34pad[port].type == MAIZOHID ||
         ds34pad[port].type == TWINHID ||
         ds34pad[port].type == MAIZOX360 || ds34pad[port].type == MAIZO_KEYBOARD || mzSonyStream(ds34pad[port].type))) {
        int oldstate;
        if (!(ds34pad[port].status & DS34USB_STATE_RUNNING))
            return 0;
        CpuSuspendIntr(&oldstate);
        hid_copy_snapshot(dst, size, port);
        ret = ds34pad[port].analog_btn & 1;
        CpuResumeIntr(oldstate);
        /* Keep the established output path, independent of the input
         * URB. No additional input transfer from the SIO2 caller. */
        if (mzSonyStream(ds34pad[port].type) && ds34pad[port].update_rum) {
            WaitSema(ds34pad[port].sema);
            cmdret = LEDRumble(ds34pad[port].oldled, ds34pad[port].lrum, ds34pad[port].rrum, port);
            if (cmdret == USB_RC_OK)
                TransferWait(ds34pad[port].cmd_sema);
            ds34pad[port].update_rum = 0;
            SignalSema(ds34pad[port].sema);
        }
        return ret;
    }

    if (ds34pad[reader].interruptEndp < 0)
        return 0;

    WaitSema(ds34pad[reader].sema);

    PollSema(ds34pad[reader].sema);

    usb_resulCode = 1;
    usb_rx_bytes = 0;
    ret = UsbInterruptTransfer(ds34pad[reader].interruptEndp, usb_buf,
                               (ds34pad[reader].type == MAIZOHID ||
                                ds34pad[reader].type == TWINHID ||
                                ds34pad[reader].type == MAIZOX360 || ds34pad[reader].type == MAIZO_KEYBOARD) ?
                                   ds34pad[reader].hid_packet_size :
                                   MAX_BUFFER_SIZE,
                               usb_data_cb, (void *)reader);

    if (ret == USB_RC_OK) {
        TransferWait(ds34pad[reader].sema);
        if (!usb_resulCode && usb_rx_bytes > 0)
            readReport(usb_buf, usb_rx_bytes, reader);

        usb_resulCode = 1;
    } else {
        DPRINTF("DS34USB: ds34usb_get_data usb transfer error %d\n", ret);
    }

    mips_memcpy(dst, ds34pad[port].data, size);
    ret = ds34pad[port].analog_btn & 1;

    if (ds34pad[port].update_rum) {
        if (ds34pad[port].type != MAIZOHID && ds34pad[port].type != TWINHID && ds34pad[port].type != MAIZOX360 && ds34pad[port].type != MAIZO_KEYBOARD) {
            cmdret = LEDRumble(ds34pad[port].oldled, ds34pad[port].lrum, ds34pad[port].rrum, port);
            if (cmdret == USB_RC_OK)
                TransferWait(ds34pad[port].cmd_sema);
            else
                DPRINTF("DS34USB: LEDRumble usb transfer error %d\n", cmdret);
        }
        ds34pad[port].update_rum = 0;
    }

    SignalSema(ds34pad[reader].sema);

    return ret;
}

void ds34usb_set_mode(int mode, int lock, int port)
{
    if (lock == 3)
        ds34pad[port].analog_btn = 3;
    else
        ds34pad[port].analog_btn = mode;
}

void ds34usb_reset()
{
    int pad;

    hid_stream_stop = 1;
    if (hid_stream_thread_id > 0) {
        TerminateThread(hid_stream_thread_id);
        DeleteThread(hid_stream_thread_id);
        hid_stream_thread_id = -1;
    }
    for (pad = 0; pad < MAX_PADS; pad++)
        usb_release(pad);
}

int ds34usb_get_status(int port)
{
    int ret;
    if (port < 0 || port >= MAX_PADS || !ds34pad[port].enabled)
        return 0;
    if (ds34pad[port].type == MAIZOHID || ds34pad[port].type == TWINHID ||
        ds34pad[port].type == MAIZOX360 || ds34pad[port].type == MAIZO_KEYBOARD)
        return ds34pad[port].status; /* Cached, no USB wait in SIO2. */

    WaitSema(ds34pad[port].sema);
    ret = ds34pad[port].status;
    SignalSema(ds34pad[port].sema);

    return ret;
}

int ds34usb_get_model(int port)
{
    int ret;

    WaitSema(ds34pad[port].sema);
    if (ds34pad[port].type == GUITAR_GH || ds34pad[port].type == GUITAR_RB) {
        ret = MODEL_GUITAR;
    } else {
        ret = MODEL_PS2;
    }
    SignalSema(ds34pad[port].sema);

    return ret;
}

int ds34usb_init(u8 pads, u8 options)
{
    int pad;
    maizoIgrStreamSony = !!(options & 2);

    if (!maizoProfilesLoaded)
        maizoDefaultProfiles(maizoProfiles);
    for (pad = 0; pad < MAX_PADS; pad++) {
        ds34pad[pad].status = 0;
        ds34pad[pad].devId = -1;
        ds34pad[pad].oldled[0] = 0;
        ds34pad[pad].oldled[1] = 0;
        ds34pad[pad].oldled[2] = 0;
        ds34pad[pad].oldled[3] = 0;
        ds34pad[pad].lrum = 0;
        ds34pad[pad].rrum = 0;
        ds34pad[pad].update_rum = 1;
        ds34pad[pad].sema = -1;
        ds34pad[pad].cmd_sema = -1;
        ds34pad[pad].controlEndp = -1;
        ds34pad[pad].interruptEndp = -1;
        ds34pad[pad].outEndp = -1;
        ds34pad[pad].enabled = (pads >> pad) & 1;
        ds34pad[pad].type = 0;

        ds34pad[pad].data[0] = 0xFF;
        ds34pad[pad].data[1] = 0xFF;
        ds34pad[pad].analog_btn = 0;

        mips_memset(&ds34pad[pad].data[2], 0x7F, 4);
        mips_memset(&ds34pad[pad].data[6], 0x00, 12);

        ds34pad[pad].sema = CreateMutex(IOP_MUTEX_UNLOCKED);
        ds34pad[pad].cmd_sema = CreateMutex(IOP_MUTEX_UNLOCKED);

        if (ds34pad[pad].sema < 0 || ds34pad[pad].cmd_sema < 0) {
            DPRINTF("DS34USB: Failed to allocate I/O semaphore.\n");
            return 0;
        }
    }

    if (UsbRegisterDriver(&usb_driver) != USB_RC_OK) {
        DPRINTF("DS34USB: Error registering USB devices\n");
        return 0;
    }

    /* Fail open: if the worker cannot be created, the old synchronous HID
     * polling path remains available (higher latency but still operable). */
    {
        iop_thread_t thread;
        thread.attr = TH_C;
        thread.thread = hid_stream_thread;
        thread.priority = 42;
        thread.stacksize = 0x1000;
        thread.option = 0;
        hid_stream_stop = 0;
        hid_stream_thread_id = CreateThread(&thread);
        if (hid_stream_thread_id > 0 &&
            StartThread(hid_stream_thread_id, NULL) < 0) {
            DeleteThread(hid_stream_thread_id);
            hid_stream_thread_id = -1;
        }
    }
    return 1;
}
