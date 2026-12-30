// The system's own headers against what device_linux.c, bus_linux.h and keys_x11.c say of them. Only compiled, never run.
#include <dbus/dbus.h>
#include <pulse/pulseaudio.h>
#include <xcb/xcb.h>
#include <xcb/xcbext.h>
#include <xcb/xinput.h>

enum { THEIR_ITER = sizeof(DBusMessageIter), THEIR_ERROR = sizeof(DBusError) };

// Ours have the names of theirs, so they are read under others.
#define DBusConnection OurConnection
#define DBusMessage OurMessage
#define DBusError OurError
#define DBusMessageIter OurIter
#include "../bus_linux.h"
_Static_assert(sizeof(OurIter) >= THEIR_ITER, "the iterator of libdbus");
_Static_assert(sizeof(OurError) == THEIR_ERROR, "the error of libdbus");
#undef DBusConnection
#undef DBusMessage
#undef DBusError
#undef DBusMessageIter

#include "../device_linux.c"
#define SAME(ours, a, theirs, b) _Static_assert(offsetof(ours, a) == offsetof(theirs, b), #a)
SAME(PulseServer, source, pa_server_info, default_source_name);
SAME(PulseSource, name, pa_source_info, name);
SAME(PulseSource, mute, pa_source_info, mute);
SAME(PulseSource, monitor_of, pa_source_info, monitor_of_sink);
SAME(PulseBuffer, fragment, pa_buffer_attr, fragsize);
SAME(PulseSpec, channels, pa_sample_spec, channels);
_Static_assert(sizeof(PulseBuffer) == sizeof(pa_buffer_attr) && sizeof(PulseSpec) == sizeof(pa_sample_spec), "sizes");
_Static_assert(FLOAT32 == PA_SAMPLE_FLOAT32LE && CONTEXT_READY == PA_CONTEXT_READY && STREAM_READY == PA_STREAM_READY, "numbers");
_Static_assert(ADJUST_LATENCY == PA_STREAM_ADJUST_LATENCY && PA_INVALID_INDEX == UINT32_MAX, "numbers");

#undef FIELD
#undef FIND
#define load load_x11
#define ask ask_x11
#define tell tell_x11
#include "../keys_x11.c"
SAME(XcbExtension, number, xcb_extension_t, global_id);
SAME(XcbRequest, extension, xcb_protocol_request_t, ext);
SAME(XcbRequest, no_answer, xcb_protocol_request_t, isvoid);
_Static_assert(offsetof(xcb_input_raw_key_press_event_t, detail) == 16 && offsetof(xcb_input_raw_key_press_event_t, sourceid) == 20, "a raw event");
_Static_assert(offsetof(xcb_input_raw_key_press_event_t, flags) == 24 && offsetof(xcb_ge_generic_event_t, event_type) == 8, "a raw event");
_Static_assert(offsetof(xcb_query_pointer_reply_t, mask) == 24 && offsetof(xcb_query_keymap_reply_t, keys) == 8, "what is held");
_Static_assert(offsetof(xcb_setup_t, vendor_len) == 24 && offsetof(xcb_setup_t, pixmap_formats_len) == 29 && sizeof(xcb_setup_t) == 40, "the setup");
_Static_assert(offsetof(xcb_setup_t, min_keycode) == 34 && sizeof(xcb_format_t) == 8, "the setup");
_Static_assert(offsetof(xcb_input_xi_device_info_t, name_len) == 8 && sizeof(xcb_input_xi_device_info_t) == 12, "a device");
_Static_assert(RAW_KEY_PRESS == XCB_INPUT_RAW_KEY_PRESS && RAW_BUTTON_RELEASE == XCB_INPUT_RAW_BUTTON_RELEASE && HIERARCHY_CHANGED == XCB_INPUT_HIERARCHY, "events");
_Static_assert(XI_SELECT_EVENTS == XCB_INPUT_XI_SELECT_EVENTS && XI_QUERY_VERSION == XCB_INPUT_XI_QUERY_VERSION && XI_QUERY_DEVICE == XCB_INPUT_XI_QUERY_DEVICE, "requests");
_Static_assert(REPEATED == XCB_INPUT_KEY_EVENT_FLAGS_KEY_REPEAT && XCB_CHECKED == XCB_REQUEST_CHECKED, "numbers");
