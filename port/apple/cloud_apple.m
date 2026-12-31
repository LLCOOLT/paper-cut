/* Save sync through iCloud Drive (port/include/port/cloud.h; Apple only).
 *
 * The memory card is a folder of .gci files (Aurora's GCI folder card,
 * <user>/<region>/Card A). The same layout is kept in a folder in iCloud
 * Drive: on the Mac, iCloud Drive's own TTYD folder; on iOS, a folder the
 * player picks once (the document picker grants lasting access to it through
 * a security-scoped bookmark, so no iCloud entitlement is needed). What is
 * done with each file, and when the player is asked, is
 * port/include/port/save_sync.h's: a copy comes from the cloud when the game
 * starts (before the card is mounted) and goes to it after the game writes one
 * and when the app goes to the background; it takes its source's modification
 * time (what releases before 0.7.1 go by); nothing is ever deleted.
 *
 * Built on its own (port/apple/apple.cmake), without the game's prefix header:
 * Objective-C's BOOL is not the Dolphin SDK's. */
#import <Foundation/Foundation.h>
#include <TargetConditionals.h>
#if TARGET_OS_IPHONE
#import <UIKit/UIKit.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "port/cloud.h"
#include "port/save_sync.h"
#include "port/tr.h"
#include <stdarg.h>

/* (declared here: this library has neither SDL's headers nor the game's) */
extern void* SDL_malloc(size_t size);
extern const char* SDL_GetError(void);
extern const char* portSettingsUserPath(void);

static NSString* const kBookmarkKey = @"cloud_folder_bookmark";
static NSURL* sFolder;      /* the cloud folder (TTYD), when there is one */
static BOOL sAccessing;     /* iOS: security-scoped access started */
static char sStatus[600];
static int sRefused; /* iOS: the last folder picked couldn't be kept */

/* english: a format, shown in the menu language (port/tr.h: the format looked up, then filled in) */
static void setStatus(const char* english, ...) {
    va_list args;
    va_start(args, english);
    vsnprintf(sStatus, sizeof(sStatus), portTr(english), args);
    va_end(args);
    fprintf(stderr, "[cloud] %s\n", sStatus);
}

const char* portCloudStatus(void) {
    return sStatus;
}

int portCloudPickRefused(void) {
    return sRefused;
}

/* The cloud folder: on the Mac iCloud Drive/TTYD (made if iCloud Drive is on);
 * on iOS the picked folder (its bookmark resolved, access started). */
static NSURL* folder(void) {
    if (sFolder != nil) {
        return sFolder;
    }
    {
        /* $TTYD_CLOUD_DIR (tests): this folder instead of iCloud Drive's */
        const char* dir = getenv("TTYD_CLOUD_DIR");
        if (dir != NULL && dir[0] != '\0') {
            sFolder = [NSURL fileURLWithPath:[NSString stringWithUTF8String:dir] isDirectory:YES];
            return sFolder;
        }
    }
#if TARGET_OS_IPHONE
    NSData* bookmark = [NSUserDefaults.standardUserDefaults dataForKey:kBookmarkKey];
    if (bookmark == nil) {
        return nil;
    }
    BOOL stale = NO;
    NSError* error = nil;
    NSURL* url = [NSURL URLByResolvingBookmarkData:bookmark options:0 relativeToURL:nil
                               bookmarkDataIsStale:&stale error:&error];
    if (url == nil) {
        setStatus("The iCloud Drive folder can't be opened (%s): choose it again",
                  error.localizedDescription.UTF8String);
        return nil;
    }
    sAccessing = [url startAccessingSecurityScopedResource];
    if (stale) {
        NSData* fresh = [url bookmarkDataWithOptions:0 includingResourceValuesForKeys:nil relativeToURL:nil error:nil];
        if (fresh != nil) {
            [NSUserDefaults.standardUserDefaults setObject:fresh forKey:kBookmarkKey];
        }
    }
    sFolder = url;
#else
    NSURL* drive = [NSFileManager.defaultManager.homeDirectoryForCurrentUser
        URLByAppendingPathComponent:@"Library/Mobile Documents/com~apple~CloudDocs" isDirectory:YES];
    BOOL isDir = NO;
    if (![NSFileManager.defaultManager fileExistsAtPath:drive.path isDirectory:&isDir] || !isDir) {
        setStatus("iCloud Drive is off on this Mac (System Settings > Apple Account > iCloud)");
        return nil;
    }
    sFolder = [drive URLByAppendingPathComponent:@"TTYD" isDirectory:YES];
    [NSFileManager.defaultManager createDirectoryAtURL:sFolder withIntermediateDirectories:YES attributes:nil
                                                 error:nil];
#endif
    return sFolder;
}

int portCloudAvailable(void) {
    return folder() != nil;
}

const char* portCloudFolderName(void) {
    static char name[256];
    NSURL* url = folder();
    snprintf(name, sizeof(name), "%s", url != nil ? url.lastPathComponent.UTF8String : "");
    return name;
}

static NSDate* modified(NSURL* url) {
    NSDate* date = nil;
    [url getResourceValue:&date forKey:NSURLContentModificationDateKey error:nil];
    return date;
}

/* The .gci files of the cloud's card folder (nil: it can't be read); files not downloaded yet
 * (".name.icloud") are asked for and listed by their real name. */
static NSArray<NSString*>* gciNames(NSURL* dir) {
    NSMutableArray<NSString*>* names = [NSMutableArray array];
    NSArray<NSString*>* entries = [NSFileManager.defaultManager contentsOfDirectoryAtPath:dir.path error:nil];
    if (entries == nil) {
        return nil; /* (not to be read now: not an empty folder) */
    }
    for (NSString* entry in entries) {
        NSString* name = entry;
        if ([name hasPrefix:@"."] && [name hasSuffix:@".icloud"]) {
            name = [[name substringFromIndex:1] stringByDeletingPathExtension];
            [NSFileManager.defaultManager startDownloadingUbiquitousItemAtURL:[dir URLByAppendingPathComponent:name]
                                                                        error:nil];
        }
        if ([name.pathExtension caseInsensitiveCompare:@"gci"] == NSOrderedSame && ![names containsObject:name]) {
            [names addObject:name];
        }
    }
    return names;
}

/* the cloud folder's <region>/Card A, for save_sync_aurora.c */
@interface TTYDCloudSide : NSObject
@property(nonatomic, strong) NSURL* dir;
@property(nonatomic, strong) NSArray<NSString*>* names; /* the files there, those iCloud still brings too */
@end
@implementation TTYDCloudSide
@end

static TTYDCloudSide* sideOf(void* me) {
    return (__bridge TTYDCloudSide*)me;
}

static NSURL* cloudFile(void* me, const char* name) {
    return [sideOf(me).dir URLByAppendingPathComponent:[NSString stringWithUTF8String:name]];
}

static int cloudName(void* me, int i, char* name, size_t size) {
    NSArray<NSString*>* names = sideOf(me).names;
    if ((NSUInteger)i >= names.count) {
        return 0;
    }
    snprintf(name, size, "%s", names[(NSUInteger)i].UTF8String);
    return 1;
}

static long long cloudTime(void* me, const char* name) {
    NSURL* url = cloudFile(me, name);
    NSDate* date = nil;
    [url removeCachedResourceValueForKey:NSURLContentModificationDateKey];
    date = modified(url);
    if (date != nil && [NSFileManager.defaultManager fileExistsAtPath:url.path]) {
        return (long long)(date.timeIntervalSince1970 * 1000.0);
    }
    /* (listed and not here: iCloud still brings it. A folder that can't be listed says nothing about its files) */
    return sideOf(me).names == nil || [sideOf(me).names containsObject:[NSString stringWithUTF8String:name]] ? -2 : -1;
}

static void* cloudRead(void* me, const char* name, size_t* size) {
    __block NSData* data = nil;
    NSError* error = nil;
    void* out;
    NSFileCoordinator* fc = [[NSFileCoordinator alloc] initWithFilePresenter:nil];
    [fc coordinateReadingItemAtURL:cloudFile(me, name) options:0 error:&error byAccessor:^(NSURL* url) {
        data = [NSData dataWithContentsOfURL:url];
    }];
    *size = data.length;
    if (data == nil || (out = SDL_malloc(data.length + 1)) == NULL) {
        return NULL;
    }
    memcpy(out, data.bytes, data.length);
    return out;
}

static int cloudWrite(void* me, const char* name, const void* bytes, size_t size, long long when) {
    __block BOOL ok = NO;
    NSError* error = nil;
    NSData* data = [NSData dataWithBytes:bytes length:size];
    NSFileCoordinator* fc = [[NSFileCoordinator alloc] initWithFilePresenter:nil];
    [fc coordinateWritingItemAtURL:cloudFile(me, name) options:NSFileCoordinatorWritingForReplacing error:&error
                        byAccessor:^(NSURL* url) {
        ok = [data writeToURL:url atomically:YES];
        if (ok && when > 0) {
            [url setResourceValue:[NSDate dateWithTimeIntervalSince1970:(double)(when / 1000)]
                           forKey:NSURLContentModificationDateKey
                            error:nil];
        }
    }];
    return ok ? 1 : 0;
}

static int syncNow(const char* userPath, const char* region, int pull) {
    @autoreleasepool {
        NSURL* cloudRoot = folder();
        if (cloudRoot == nil) {
            return 0;
        }
        NSString* sub = [NSString stringWithFormat:@"%s/Card A", region];
        NSURL* cloud = [cloudRoot URLByAppendingPathComponent:sub isDirectory:YES];
        NSURL* local = [[NSURL fileURLWithPath:[NSString stringWithUTF8String:userPath] isDirectory:YES]
            URLByAppendingPathComponent:sub isDirectory:YES];
        [NSFileManager.defaultManager createDirectoryAtURL:cloud withIntermediateDirectories:YES attributes:nil error:nil];
        [NSFileManager.defaultManager createDirectoryAtURL:local withIntermediateDirectories:YES attributes:nil error:nil];
        TTYDCloudSide* side = [[TTYDCloudSide alloc] init];
        side.dir = cloud;
        side.names = gciNames(cloud);
        if (pull) {
            /* a moment for files iCloud is still downloading */
            for (int wait = 0; wait < 50; wait++) {
                BOOL pending = NO;
                for (NSString* name in side.names) {
                    if (![NSFileManager.defaultManager fileExistsAtPath:[cloud URLByAppendingPathComponent:name].path]) {
                        pending = YES;
                    }
                }
                if (!pending) {
                    break;
                }
                [NSThread sleepForTimeInterval:0.1];
            }
        }
        const PortSyncSide calls = {(__bridge void*)side, cloudName, cloudTime, cloudRead, cloudWrite};
        const PortSyncDone done = portSyncRun(&calls, userPath, region, pull);
        if (done.waiting) {
            setStatus("The sync folder has a newer save from another device: this one waits. Start the game "
                      "again to choose which to keep.");
        } else if (done.partial) {
            setStatus("A save in the sync folder isn't all there yet (still syncing?): it's left until the "
                      "next start.");
        } else if (done.failed) {
            setStatus("Could not copy %s: %s", region, SDL_GetError());
        } else if (pull && done.copied) {
            setStatus("%d save file(s) brought from iCloud Drive", done.copied);
        } else if (pull) {
            setStatus("Saves are the same as in iCloud Drive");
        } else if (done.copied) {
            setStatus("%d save file(s) copied to iCloud Drive", done.copied);
        }
        return done.copied;
    }
}

static dispatch_queue_t sQueue; /* pushes, one at a time */

int portCloudSync(const char* userPath, const char* region, int pull) {
    if (pull) {
        portCloudFlush(); /* (one at a time: the list of what matched is theirs both) */
        return syncNow(userPath, region, 1); /* now: the card is mounted next */
    }
    /* a push in the background: iCloud's coordination may wait */
    if (sQueue == nil) {
        sQueue = dispatch_queue_create("ttyd.cloud", DISPATCH_QUEUE_SERIAL);
    }
    NSString* user = [NSString stringWithUTF8String:userPath];
    NSString* reg = [NSString stringWithUTF8String:region];
    dispatch_async(sQueue, ^{
        syncNow(user.UTF8String, reg.UTF8String, 0);
    });
    return 0;
}

/* Waits for the pushes queued so far (going to the background, quitting:
 * the app may be suspended or gone next). */
void portCloudFlush(void) {
    if (sQueue != nil) {
        dispatch_sync(sQueue, ^{
        });
    }
}

#if TARGET_OS_IPHONE
/* The folder picker (iOS): the chosen folder's bookmark is kept. */
@interface TTYDCloudPicker : NSObject <UIDocumentPickerDelegate>
@property(nonatomic) int state; /* 1 open, 2 chosen, 3 cancelled */
@end

@implementation TTYDCloudPicker
- (void)documentPicker:(UIDocumentPickerViewController*)controller didPickDocumentsAtURLs:(NSArray<NSURL*>*)urls {
    NSURL* url = urls.firstObject;
    BOOL access = [url startAccessingSecurityScopedResource];
    NSError* error = nil;
    NSData* bookmark = [url bookmarkDataWithOptions:0
                     includingResourceValuesForKeys:nil
                                      relativeToURL:nil
                                              error:&error];
    if (access) {
        [url stopAccessingSecurityScopedResource];
    }
    if (bookmark != nil) {
        portCloudFlush();
        if (portSettingsUserPath() != NULL) {
            portSyncForget(portSettingsUserPath()); /* (whatever this folder holds is asked about, never replaced) */
        }
        [NSUserDefaults.standardUserDefaults setObject:bookmark forKey:kBookmarkKey];
        if (sAccessing && sFolder != nil) {
            [sFolder stopAccessingSecurityScopedResource];
        }
        sFolder = nil;
        sAccessing = NO;
        setStatus("Saves sync with %s", url.lastPathComponent.UTF8String);
    } else {
        /* (nothing was said: the folder there was, or none, went on) */
        const char* why = error.localizedDescription.UTF8String;
        setStatus("The iCloud Drive folder can't be opened (%s): choose it again", why != NULL ? why : "?");
    }
    sRefused = bookmark == nil;
    self.state = 2;
}
- (void)documentPickerWasCancelled:(UIDocumentPickerViewController*)controller {
    self.state = 3;
}
@end

static TTYDCloudPicker* sPicker;

static UIViewController* topController(void) {
    for (UIScene* scene in UIApplication.sharedApplication.connectedScenes) {
        if ([scene isKindOfClass:UIWindowScene.class]) {
            for (UIWindow* w in ((UIWindowScene*)scene).windows) {
                if (w.isKeyWindow) {
                    UIViewController* vc = w.rootViewController;
                    while (vc.presentedViewController != nil) {
                        vc = vc.presentedViewController;
                    }
                    return vc;
                }
            }
        }
    }
    return nil;
}

int portCloudPickFolder(void) {
    UIViewController* top = topController();
    if (top == nil) {
        return 0;
    }
    if (sPicker == nil) {
        sPicker = [[TTYDCloudPicker alloc] init];
    }
    UIDocumentPickerViewController* picker =
        [[UIDocumentPickerViewController alloc] initForOpeningContentTypes:@[ UTTypeFolder ]];
    picker.delegate = sPicker;
    picker.directoryURL = nil;
    sPicker.state = 1;
    [top presentViewController:picker animated:YES completion:nil];
    return 1;
}

void portCloudForget(void) {
    [NSUserDefaults.standardUserDefaults removeObjectForKey:kBookmarkKey];
    if (sAccessing && sFolder != nil) {
        [sFolder stopAccessingSecurityScopedResource];
    }
    sFolder = nil;
    sAccessing = NO;
    sRefused = 0;
    setStatus("No iCloud Drive folder");
}
#else
int portCloudPickFolder(void) {
    return 0; /* the Mac uses iCloud Drive/TTYD */
}

void portCloudForget(void) {}
#endif
