// For systems whose pictures are not done yet. The made-up pictures in pattern.c work everywhere.
#include "picture_box.h"

uint32_t picture_box_can(void) { return 0; }

int32_t picture_box_open_encoder(uint32_t w, uint32_t h, uint32_t fps, uint32_t kbit) {
    (void)w, (void)h, (void)fps, (void)kbit;
    return PICTURE_BOX_NOT_HERE;
}

uint32_t picture_box_encode(int32_t handle, const uint8_t *pixels, size_t len, uint64_t at_ms, uint32_t key) {
    (void)handle, (void)pixels, (void)len, (void)at_ms, (void)key;
    return 0;
}

uint32_t picture_box_next_encoded(int32_t handle, PictureBoxEncoded *about) {
    (void)handle, (void)about;
    return 0;
}

uint32_t picture_box_take_encoded(int32_t handle, uint8_t *bytes, size_t room) {
    (void)handle, (void)bytes, (void)room;
    return 0;
}

uint32_t picture_box_set_rate(int32_t handle, uint32_t kbit) {
    (void)handle, (void)kbit;
    return 0;
}

void picture_box_close_encoder(int32_t handle) { (void)handle; }

int32_t picture_box_open_decoder(void) { return PICTURE_BOX_NOT_HERE; }

int32_t picture_box_decode(int32_t handle, const uint8_t *bytes, size_t len) {
    (void)handle, (void)bytes, (void)len;
    return PICTURE_BOX_BAD;
}

uint32_t picture_box_next_picture(int32_t handle, PictureBoxSize *size) {
    (void)handle, (void)size;
    return 0;
}

uint32_t picture_box_take_picture(int32_t handle, uint8_t *pixels, size_t len) {
    (void)handle, (void)pixels, (void)len;
    return 0;
}

void picture_box_close_decoder(int32_t handle) { (void)handle; }

uint32_t picture_box_camera_here(void) { return 0; }
void picture_box_camera_open(uint32_t pretend) { (void)pretend; }
void picture_box_camera_close(void) {}

int32_t picture_box_camera_next(PictureBoxEncoded *about, uint32_t key) {
    (void)about, (void)key;
    return -1;
}

uint32_t picture_box_camera_take(uint8_t *bytes, size_t room) {
    (void)bytes, (void)room;
    return 0;
}

uint32_t picture_box_camera_mirror(PictureBoxSize *size) {
    (void)size;
    return 0;
}

uint32_t picture_box_camera_take_mirror(uint8_t *pixels, size_t len) {
    (void)pixels, (void)len;
    return 0;
}

size_t picture_box_camera_why(uint8_t *text, size_t room) {
    (void)text, (void)room;
    return 0;
}

uint32_t picture_box_camera_pretend(uint32_t w, uint32_t h, const uint8_t *pixels, size_t len) {
    (void)w, (void)h, (void)pixels, (void)len;
    return 0;
}
