// The real microphone, the one that the system uses: a queue of small buffers, for input only. It is not the voice unit,
// so nothing that plays gets quieter, and no speaker is needed.
#include "engine.h"
#include <ApplicationServices/ApplicationServices.h>
#include <AudioToolbox/AudioToolbox.h>
#import <AVFoundation/AVFoundation.h>
#include <CoreAudio/CoreAudio.h>
#include <IOKit/IOMessage.h>
#include <IOKit/pwr_mgt/IOPMLib.h>
#include <stdatomic.h>
#include <string.h>

// A buffer is 20 ms, which is also how late the last word can be.
enum { BUFFERS = 8, SLICE = RATE / 50, LOOK_EVERY = 5, STILL_FOR = 30 };

static const char NO_MICROPHONE[] = "There is no microphone.";
static const char NO_ANSWER[] = "The microphone stopped answering, so it was closed.";
static const char LOCKED[] = "The screen is locked, so the microphone is closed.";
static const char SLEPT[] = "The computer went to sleep, so the microphone was closed.";

static AudioQueueRef queue;
static AudioQueueBufferRef buffers[BUFFERS];
static dispatch_queue_t turns;
static AudioDeviceID used;
static _Atomic uint32_t beats;
static uint32_t last_beat;
static int looks, still;

// Permission. Reading how it stands never makes the system ask. The question is put once, and nobody waits for the answer.
static const char *allowed(bool ask) {
    static _Atomic bool asked;
    @autoreleasepool {
        AVAuthorizationStatus stands = [AVCaptureDevice authorizationStatusForMediaType:AVMediaTypeAudio];
        if (stands == AVAuthorizationStatusAuthorized) return NULL;
        if (stands != AVAuthorizationStatusNotDetermined) return talk_key_not_allowed;
        if (!ask) return atomic_load(&asked) ? talk_key_still_asking : talk_key_not_asked;
        if (!atomic_exchange(&asked, true)) {
            [AVCaptureDevice requestAccessForMediaType:AVMediaTypeAudio completionHandler:^(BOOL yes) { (void)yes; }];
        }
        return talk_key_still_asking;
    }
}

static AudioDeviceID usual(void) {
    AudioDeviceID device = kAudioObjectUnknown;
    AudioObjectPropertyAddress at = {kAudioHardwarePropertyDefaultInputDevice, kAudioObjectPropertyScopeGlobal, kAudioObjectPropertyElementMain};
    UInt32 size = sizeof device;
    return AudioObjectGetPropertyData(kAudioObjectSystemObject, &at, 0, NULL, &size, &device) ? kAudioObjectUnknown : device;
}

// Sleep and the locked screen.

static io_connect_t power;

static void power_changed(void *unused, io_service_t service, natural_t what, void *argument) {
    (void)unused, (void)service;
    if (what == kIOMessageSystemWillSleep) talk_key_engine_shut(SLEPT);
    if (what == kIOMessageSystemWillSleep || what == kIOMessageCanSystemSleep) IOAllowPowerChange(power, (long)argument);
}

// Once for the life of the program. The system waits with sleeping until power_changed has answered.
static void listen_for_sleep(void) {
    IONotificationPortRef port = NULL;
    io_object_t notifier;
    if (power) return;
    power = IORegisterForSystemPower(NULL, &port, power_changed, &notifier);
    if (power) IONotificationPortSetDispatchQueue(port, dispatch_queue_create("talk_key.sleep", NULL));
}

// Asked again and again, because the notice of it only comes to a main thread that runs a loop.
static bool screen_locked(void) {
    CFDictionaryRef session = CGSessionCopyCurrentDictionary();
    if (!session) return true;
    CFTypeRef locked = CFDictionaryGetValue(session, CFSTR("CGSSessionScreenIsLocked"));
    CFTypeRef in_front = CFDictionaryGetValue(session, kCGSessionOnConsoleKey);
    bool yes = (locked && CFEqual(locked, kCFBooleanTrue)) || (in_front && CFEqual(in_front, kCFBooleanFalse));
    CFRelease(session);
    return yes;
}

// Starting and stopping.

static void take_turn(uint32_t ticket, AudioQueueRef from, AudioQueueBufferRef buffer) {
    // A late one must not touch a buffer that stop() has given back.
    if (!talk_key_engine_wants(ticket)) return;
    atomic_fetch_add_explicit(&beats, 1, memory_order_relaxed);
    talk_key_engine_record(ticket, buffer->mAudioData, buffer->mAudioDataByteSize / sizeof(float));
    memset(buffer->mAudioData, 0, buffer->mAudioDataBytesCapacity);
    AudioQueueEnqueueBuffer(from, buffer, 0, NULL);
}

static bool start_queue(uint32_t ticket) {
    AudioStreamBasicDescription pcm = {RATE, kAudioFormatLinearPCM, kAudioFormatFlagIsFloat | kAudioFormatFlagIsPacked, 4, 1, 4, 1, 32, 0};
    if (!turns) turns = dispatch_queue_create("talk_key.sound", dispatch_queue_attr_make_with_qos_class(DISPATCH_QUEUE_SERIAL, QOS_CLASS_USER_INTERACTIVE, 0));
    OSStatus no = AudioQueueNewInputWithDispatchQueue(&queue, &pcm, 0, turns,
        ^(AudioQueueRef from, AudioQueueBufferRef buffer, const AudioTimeStamp *time, UInt32 n, const AudioStreamPacketDescription *packets) {
          (void)time, (void)n, (void)packets;
          take_turn(ticket, from, buffer);
        });
    if (no) {
        queue = NULL;
        return false;
    }
    for (int i = 0; i < BUFFERS; i++) {
        if (AudioQueueAllocateBuffer(queue, SLICE * sizeof(float), &buffers[i])) return false;
        if (AudioQueueEnqueueBuffer(queue, buffers[i], 0, NULL)) return false;
    }
    return !AudioQueueStart(queue, NULL);
}

static void stop(void) {
    @autoreleasepool {
        if (!queue) return;
        AudioQueueStop(queue, true);
        // Whoever began a turn before the gate was shut is done after this. Whoever begins one now turns back at the gate.
        dispatch_sync(turns, ^{});
        for (int i = 0; i < BUFFERS; i++) {
            if (buffers[i]) memset(buffers[i]->mAudioData, 0, buffers[i]->mAudioDataBytesCapacity);
            buffers[i] = NULL;
        }
        AudioQueueDispose(queue, true);
        queue = NULL;
    }
}

static const char *start(uint32_t ticket) {
    @autoreleasepool {
        if (screen_locked()) return LOCKED;
        listen_for_sleep();
        // Without this the HAL can wait for the loop of a main thread to tell it of new devices.
        AudioObjectPropertyAddress loop = {kAudioHardwarePropertyRunLoop, kAudioObjectPropertyScopeGlobal, kAudioObjectPropertyElementMain};
        CFRunLoopRef none = NULL;
        AudioObjectSetPropertyData(kAudioObjectSystemObject, &loop, 0, NULL, sizeof none, &none);
        used = usual();
        if (used == kAudioObjectUnknown) return NO_MICROPHONE;
        last_beat = atomic_load(&beats);
        looks = still = 0;
        return start_queue(ticket) ? NULL : talk_key_not_started;
    }
}

static Health check(const char **why) {
    @autoreleasepool {
        uint32_t beat = atomic_load(&beats);
        if (beat != last_beat) {
            last_beat = beat;
            still = 0;
        } else if (++still > STILL_FOR) {
            *why = NO_ANSWER;
            return START_AGAIN;
        }
        if (++looks % LOOK_EVERY) return ALL_WELL;
        if (screen_locked()) {
            *why = LOCKED;
            return GIVE_UP;
        }
        // Somebody put on a headset, or took it off.
        return usual() == used ? ALL_WELL : START_AGAIN;
    }
}

const Device talk_key_real_device = {allowed, start, stop, check};
