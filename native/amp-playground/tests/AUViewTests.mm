// Exercise the installed AU wrapper and Cocoa factory, rather than linking the
// processor/editor directly. This is deliberately an ordinary (unsandboxed)
// host: it verifies bundle/UI integration, not Gatekeeper or Logic's approval UI.
#import <Cocoa/Cocoa.h>
#import <AudioToolbox/AudioToolbox.h>
#import <AudioUnit/AUCocoaUIView.h>
#import <objc/runtime.h>
#include <dlfcn.h>
#include <algorithm>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <stdexcept>
#include <string>

namespace {
void require(bool ok, const std::string& message) {
    if (!ok) throw std::runtime_error(message);
}

void check(OSStatus status, const char* operation) {
    require(status == noErr, std::string(operation) + " failed (OSStatus " + std::to_string(status) + ")");
}

void pumpEvents() {
    const auto end = [NSDate dateWithTimeIntervalSinceNow:0.15];
    while ([end timeIntervalSinceNow] > 0) {
        NSEvent* event = [NSApp nextEventMatchingMask:NSEventMaskAny untilDate:end
                                             inMode:NSDefaultRunLoopMode dequeue:YES];
        if (event != nil) [NSApp sendEvent:event];
        [NSApp updateWindows];
    }
}

void capture(NSView* view, NSString* path) {
    require(view != nil && view.subviews.count > 0, "Cocoa factory returned an empty view hierarchy");
    const auto bounds = view.bounds;
    require(bounds.size.width >= 880 && bounds.size.height >= 680, "Native editor bounds are too small");
    [view setNeedsDisplay:YES];
    [view displayIfNeeded];
    pumpEvents();
    NSBitmapImageRep* image = [view bitmapImageRepForCachingDisplayInRect:bounds];
    require(image != nil, "Cannot create native editor bitmap");
    [view cacheDisplayInRect:bounds toBitmapImageRep:image];

    // A non-nil NSView can still be a blank placeholder. Check the actual native
    // drawing for light, dark and orange pixels used throughout our editor.
    unsigned light = 0, dark = 0, orange = 0;
    for (NSInteger y = 0; y < image.pixelsHigh; y += std::max<NSInteger>(1, image.pixelsHigh / 100)) {
        for (NSInteger x = 0; x < image.pixelsWide; x += std::max<NSInteger>(1, image.pixelsWide / 100)) {
            NSColor* color = [[image colorAtX:x y:y] colorUsingColorSpace:NSColorSpace.deviceRGBColorSpace];
            if (color == nil || color.alphaComponent < 0.9) continue;
            const auto r = color.redComponent, g = color.greenComponent, b = color.blueComponent;
            if (std::min({ r, g, b }) > 0.8) ++light;
            if (std::max({ r, g, b }) < 0.4) ++dark;
            if (r > 0.6 && r > g + 0.2 && g > b + 0.06) ++orange;
        }
    }
    NSData* png = [image representationUsingType:NSBitmapImageFileTypePNG properties:@{}];
    NSError* error = nil;
    require(png != nil && [png writeToFile:path options:NSDataWritingAtomic error:&error],
            "Could not save native AU editor screenshot");
    std::printf("  native bitmap: %ld x %ld; light=%u dark=%u orange=%u; %s\n",
                static_cast<long>(image.pixelsWide), static_cast<long>(image.pixelsHigh),
                light, dark, orange, path.UTF8String);
    require(light > 200 && dark > 50 && orange > 10, "Native AU editor rendered a blank/incomplete image");
}

struct Unit {
    AudioUnit value = nullptr;
    ~Unit() { if (value != nullptr) AudioComponentInstanceDispose(value); }
};

struct CocoaInfo {
    explicit CocoaInfo(UInt32 size) : bytes(size), data(static_cast<AudioUnitCocoaViewInfo*>(std::calloc(1, size))) {
        require(data != nullptr, "Could not allocate Cocoa view property");
    }
    ~CocoaInfo() {
        if (data->mCocoaAUViewBundleLocation != nullptr) CFRelease(data->mCocoaAUViewBundleLocation);
        const auto count = (bytes - offsetof(AudioUnitCocoaViewInfo, mCocoaAUViewClass)) / sizeof(CFStringRef);
        for (std::size_t i = 0; i < count; ++i)
            if (data->mCocoaAUViewClass[i] != nullptr) CFRelease(data->mCocoaAUViewClass[i]);
        std::free(data);
    }
    UInt32 bytes;
    AudioUnitCocoaViewInfo* data;
};

void testEditor(AudioUnit unit, NSString* expectedExecutable, NSString* outputPrefix) {
    UInt32 size = 0;
    Boolean writable = false;
    check(AudioUnitGetPropertyInfo(unit, kAudioUnitProperty_CocoaUI, kAudioUnitScope_Global, 0,
                                  &size, &writable), "Query CocoaUI property");
    require(size >= sizeof(AudioUnitCocoaViewInfo), "AU does not advertise a Cocoa view factory");
    CocoaInfo info(size);
    check(AudioUnitGetProperty(unit, kAudioUnitProperty_CocoaUI, kAudioUnitScope_Global, 0,
                              info.data, &size), "Read CocoaUI property");
    NSURL* bundleURL = (__bridge NSURL*) info.data->mCocoaAUViewBundleLocation;
    NSString* className = (__bridge NSString*) info.data->mCocoaAUViewClass[0];
    require(bundleURL != nil && className.length > 0, "AU returned no Cocoa view bundle/class");
    std::printf("  CocoaUI: bundle=%s class=%s\n", bundleURL.path.UTF8String, className.UTF8String);
    NSBundle* viewBundle = [NSBundle bundleWithURL:bundleURL];
    require(viewBundle != nil, "Cannot locate AU Cocoa view bundle");
    Class factoryClass = [viewBundle classNamed:className];
    require(factoryClass != Nil && [factoryClass conformsToProtocol:@protocol(AUCocoaUIBase)],
            "AU Cocoa factory does not implement AUCocoaUIBase");

    // JUCE's dynamically registered factory can report the host's bundle URL.
    // Verify the factory implementation's actual dylib to reject stale installs.
    Dl_info origin {};
    const auto implementation = class_getMethodImplementation(factoryClass, @selector(uiViewForAudioUnit:withSize:));
    require(implementation != nullptr && dladdr(reinterpret_cast<const void*>(implementation), &origin) != 0,
            "Cannot identify AU Cocoa factory implementation");
    NSString* actualExecutable = [[NSString stringWithUTF8String:origin.dli_fname] stringByResolvingSymlinksInPath];
    std::printf("  Cocoa factory implementation: %s\n", actualExecutable.UTF8String);
    require([actualExecutable isEqualToString:expectedExecutable.stringByResolvingSymlinksInPath],
            "AU registry loaded a different installed bundle");

    NSObject<AUCocoaUIBase>* factory = [[factoryClass alloc] init];
    require(factory != nil, "Cannot instantiate AU Cocoa factory");
    @autoreleasepool {
        NSView* view = [factory uiViewForAudioUnit:unit withSize:NSMakeSize(1000, 760)];
        require(view != nil, "AU Cocoa factory returned nil before AudioUnitInitialize");
        NSWindow* window = [[NSWindow alloc] initWithContentRect:NSMakeRect(-16000, -16000, 1000, 760)
                                                     styleMask:NSWindowStyleMaskBorderless
                                                       backing:NSBackingStoreBuffered defer:NO];
        window.releasedWhenClosed = NO;
        window.contentView = view;
        [window orderFront:nil];
        capture(view, [outputPrefix stringByAppendingString:@"-initial.png"]);

        check(AudioUnitInitialize(unit), "Initialize AU with visible editor");
        pumpEvents();
        check(AudioUnitUninitialize(unit), "Uninitialize AU with visible editor");
        // The AU owns its editor size. Resizing this outer NSView alone crops
        // JUCE's child; it does not exercise the editor's resize controls. Keep
        // the native size here and test actual minimum layout in EditorTests.
        capture(view, [outputPrefix stringByAppendingString:@"-uninitialized.png"]);
        window.contentView = nil;
        [window close];
    }
    // Drain the factory's autoreleased view before reopening, so the old editor
    // is actually destroyed rather than transferred into another wrapper view.
    pumpEvents();
    @autoreleasepool {
        NSView* reopened = [factory uiViewForAudioUnit:unit withSize:NSMakeSize(1000, 760)];
        require(reopened != nil && reopened.subviews.count > 0, "AU Cocoa view could not reopen after uninitialization");
    }
}

void testProduct(NSString* components, NSString* output, const char* variant, OSType subtype, UInt32 channels) {
    NSString* name = [NSString stringWithFormat:@"Amp Playground %s", variant];
    NSString* componentPath = [components stringByAppendingPathComponent:[name stringByAppendingString:@".component"]];
    NSBundle* bundle = [NSBundle bundleWithPath:componentPath];
    require(bundle != nil && bundle.executablePath != nil, "Expected installed AU bundle is missing");

    AudioComponentDescription description { kAudioUnitType_Effect, subtype, 'EnBr', 0, 0 };
    AudioComponent component = AudioComponentFindNext(nullptr, &description);
    require(component != nullptr, "Installed AU was not discovered by AudioComponentFindNext");
    Unit unit;
    check(AudioComponentInstanceNew(component, &unit.value), "Instantiate installed Audio Unit");
    AudioStreamBasicDescription format {};
    format.mSampleRate = 48000;
    format.mFormatID = kAudioFormatLinearPCM;
    format.mFormatFlags = kAudioFormatFlagsNativeFloatPacked | kAudioFormatFlagIsNonInterleaved;
    format.mBytesPerPacket = format.mBytesPerFrame = sizeof(float);
    format.mFramesPerPacket = 1;
    format.mChannelsPerFrame = channels;
    format.mBitsPerChannel = 32;
    check(AudioUnitSetProperty(unit.value, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Input, 0,
                               &format, sizeof(format)), "Set AU input format");
    check(AudioUnitSetProperty(unit.value, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Output, 0,
                               &format, sizeof(format)), "Set AU output format");
    @autoreleasepool {
        NSString* prefix = [output stringByAppendingPathComponent:
                            [NSString stringWithFormat:@"au-%s-%s", variant, channels == 1 ? "mono" : "stereo"]];
        testEditor(unit.value, bundle.executablePath, prefix);
    }
    std::printf("PASS installed %s %s AU: Cocoa factory, rendered editor and initialize/uninitialize/reopen lifecycle\n",
                variant, channels == 1 ? "mono" : "stereo");
}
}

int main(int argc, const char* argv[]) {
    @autoreleasepool {
        if (argc != 3) {
            std::fprintf(stderr, "Usage: AmpAUViewTests <installed Components directory> <image output directory>\n");
            return 2;
        }
        [NSApplication sharedApplication];
        [NSApp setActivationPolicy:NSApplicationActivationPolicyAccessory];
        [NSApp finishLaunching];
        NSString* components = [NSString stringWithUTF8String:argv[1]];
        NSString* output = [NSString stringWithUTF8String:argv[2]];
        NSError* error = nil;
        if (![[NSFileManager defaultManager] createDirectoryAtPath:output withIntermediateDirectories:YES
                                                      attributes:nil error:&error]) {
            std::fprintf(stderr, "FAIL cannot create image output directory\n");
            return 1;
        }
        @try {
            try {
                for (UInt32 channels : { 1u, 2u }) {
                    testProduct(components, output, "Live", 'AmLv', channels);
                    testProduct(components, output, "Studio", 'AmSt', channels);
                }
            } catch (const std::exception& exception) {
                std::fprintf(stderr, "FAIL %s\n", exception.what());
                return 1;
            }
        } @catch (NSException* exception) {
            std::fprintf(stderr, "FAIL Objective-C exception: %s\n", exception.reason.UTF8String);
            return 1;
        }
        std::puts("4 installed AU view checks passed. Gatekeeper and Logic sandbox approval require separate testing.");
        return 0;
    }
}
