// Between the parts of the camera, on macOS.
#pragma once
#include "engine.h"

// What takes pictures and gives them to camera_frame. All words are constants, so that they can be read at any time.
typedef struct {
    // NULL when it may be opened, STILL_ASKING_CAMERA while the person has not decided, else why not.
    // Makes the system ask when nobody was asked yet. A screen that is locked meanwhile is a reason, too.
    const char *(*allowed)(void);
    // NULL when it runs, else why not.
    const char *(*start)(uint32_t ticket);
    // After this it is closed, its light goes out, and no callback runs. Also called after a start that failed.
    void (*stop)(void);
    // Called about ten times a second while it runs. NULL when it may go on, else why not.
    const char *(*check)(void);
} Camera;

extern const char STILL_ASKING_CAMERA[], CAMERA_NOT_ALLOWED[];
extern const Camera real_camera;
// Whether there is a real one. Never opens it, and never makes the system ask.
bool camera_here(void);

// One picture, on whatever thread the camera has. With a ticket that is no longer valid nothing happens.
void camera_frame(uint32_t ticket, CVPixelBufferRef picture);
// Closes it and says why. When it returns the camera is closed.
void camera_shut(const char *why);
