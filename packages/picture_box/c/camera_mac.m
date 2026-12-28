// The real camera, the one that the system uses. camera.c decides when it is opened, and no test starts it.
#import <AVFoundation/AVFoundation.h>
#include "camera.h"
#include <ApplicationServices/ApplicationServices.h>
#include <IOKit/IOMessage.h>
#include <IOKit/pwr_mgt/IOPMLib.h>

static const char NO_CAMERA[] = "There is no camera.";
static const char NOT_STARTED[] = "The camera could not be started.";
static const char AWAY[] = "The screen is locked or off, so the camera is closed.";
static const char GONE[] = "The camera was unplugged or used by something else, so it is closed.";
static const char SLEPT[] = "The computer went to sleep, so the camera was closed.";

@interface PictureBoxEye : NSObject <AVCaptureVideoDataOutputSampleBufferDelegate> {
  @public
    uint32_t ticket;
}
@end

@implementation PictureBoxEye
- (void)captureOutput:(AVCaptureOutput *)output didOutputSampleBuffer:(CMSampleBufferRef)sample fromConnection:(AVCaptureConnection *)connection {
    CVImageBufferRef picture = CMSampleBufferGetImageBuffer(sample);
    if (picture) camera_frame(ticket, picture);
}
@end

static AVCaptureDevice *device;
static AVCaptureSession *session;
static AVCaptureVideoDataOutput *output;
static PictureBoxEye *eye;
static dispatch_queue_t queue;
static IOPMAssertionID awake;

bool camera_here(void) {
    @autoreleasepool {
        return [AVCaptureDevice defaultDeviceWithMediaType:AVMediaTypeVideo] != nil;
    }
}

// Sleep, the locked screen, and the screen that is off.

static void power_changed(void *power, io_service_t service, natural_t what, void *argument) {
    (void)service;
    if (what == kIOMessageSystemWillSleep) camera_shut(SLEPT);
    if (what == kIOMessageSystemWillSleep || what == kIOMessageCanSystemSleep) IOAllowPowerChange(*(io_connect_t *)power, (long)argument);
}

// Once for the life of the program. The system waits with sleeping until power_changed has answered.
static void listen_for_sleep(void) {
    static io_connect_t power;
    IONotificationPortRef port = NULL;
    io_object_t notifier;
    if (power) return;
    power = IORegisterForSystemPower(&power, &port, power_changed, &notifier);
    if (power) IONotificationPortSetDispatchQueue(port, dispatch_queue_create("picture_box.sleep", NULL));
}

// Asked again and again, because the notice of it only comes to a main thread that runs a loop.
static const char *away(void) {
    CFDictionaryRef now = CGSessionCopyCurrentDictionary();
    if (!now) return AWAY;
    CFTypeRef locked = CFDictionaryGetValue(now, CFSTR("CGSSessionScreenIsLocked"));
    CFTypeRef in_front = CFDictionaryGetValue(now, kCGSessionOnConsoleKey);
    bool yes = (locked && CFEqual(locked, kCFBooleanTrue)) || (in_front && CFEqual(in_front, kCFBooleanFalse)) ||
                CGDisplayIsAsleep(CGMainDisplayID());
    CFRelease(now);
    return yes ? AWAY : NULL;
}

// Permission. Reading how it stands never makes the system ask.
static const char *allowed(void) {
    static bool asked;
    // Also while it is asked, or a yes after the lock would open the camera without another click.
    const char *gone = away();
    if (gone) return gone;
    listen_for_sleep();
    @autoreleasepool {
        AVAuthorizationStatus stands = [AVCaptureDevice authorizationStatusForMediaType:AVMediaTypeVideo];
        if (stands == AVAuthorizationStatusAuthorized) return NULL;
        // The system ends an app that asks without saying what for.
        NSBundle *app = NSBundle.mainBundle;
        bool silent = app.bundleIdentifier && ![app objectForInfoDictionaryKey:@"NSCameraUsageDescription"];
        if (stands != AVAuthorizationStatusNotDetermined || silent) return CAMERA_NOT_ALLOWED;
        if (!asked) {
            asked = true;
            // The answer is read above, so nothing is left for the block to do.
            [AVCaptureDevice requestAccessForMediaType:AVMediaTypeVideo completionHandler:^(BOOL yes) { (void)yes; }];
        }
        return STILL_ASKING_CAMERA;
    }
}

// Starting and stopping.

static const char *check(void) {
    const char *why = away();
    if (why) return why;
    @autoreleasepool {
        return device.connected && session.running ? NULL : GONE;
    }
}

static const char *open_it(uint32_t ticket) {
    device = [AVCaptureDevice defaultDeviceWithMediaType:AVMediaTypeVideo];
    if (!device) return NO_CAMERA;
    AVCaptureDeviceInput *input = [AVCaptureDeviceInput deviceInputWithDevice:device error:nil];
    session = [AVCaptureSession new];
    output = [AVCaptureVideoDataOutput new];
    eye = [PictureBoxEye new];
    eye->ticket = ticket;
    if (!queue) queue = dispatch_queue_create("picture_box.camera", DISPATCH_QUEUE_SERIAL);
    if (!input || ![session canAddInput:input]) return NOT_STARTED;
    [session beginConfiguration];
    [session addInput:input];
    for (AVCaptureSessionPreset size in @[ AVCaptureSessionPreset1280x720, AVCaptureSessionPreset640x480, AVCaptureSessionPreset1920x1080, AVCaptureSessionPresetMedium ]) {
        if (![session canSetSessionPreset:size]) continue;
        session.sessionPreset = size;
        break;
    }
    output.videoSettings = @{(id)kCVPixelBufferPixelFormatTypeKey : @(kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange)};
    output.alwaysDiscardsLateVideoFrames = YES;
    [output setSampleBufferDelegate:eye queue:queue];
    bool fits = [session canAddOutput:output];
    if (fits) [session addOutput:output];
    [session commitConfiguration];
    if (!fits) return NOT_STARTED;
    [session startRunning];
    return session.running ? NULL : NOT_STARTED;
}

static const char *start(uint32_t ticket) {
    @autoreleasepool {
        @try {
            const char *why = open_it(ticket);
            // Whoever talks does not touch the keys, and the screen must not go dark over that.
            if (!why && IOPMAssertionCreateWithName(kIOPMAssertPreventUserIdleDisplaySleep, kIOPMAssertionLevelOn, CFSTR("The camera is on in a call"), &awake))
                awake = 0;
            return why;
        } @catch (NSException *odd) {
            return NOT_STARTED;
        }
    }
}

static void stop(void) {
    @autoreleasepool {
        @try {
            [session stopRunning];
            [output setSampleBufferDelegate:nil queue:nil];
        } @catch (NSException *odd) {
        }
        // What still waits there finds its ticket gone.
        if (queue) dispatch_sync(queue, ^{});
        // Without anybody who holds it the device is closed, whatever became of the above.
        device = nil;
        session = nil;
        output = nil;
        eye = nil;
    }
    if (awake) IOPMAssertionRelease(awake);
    awake = 0;
}

const Camera real_camera = {allowed, start, stop, check};
