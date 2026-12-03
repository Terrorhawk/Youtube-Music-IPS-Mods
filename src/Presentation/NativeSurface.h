// Native UI reattachment, without watch URLs or loading another playback.
static __weak id IPSWatchHost;
static id IPSRetainedWatch;
static BOOL IPSBindingSurface;
static char IPSArtworkVideoKey;
@interface IPSArtworkLoader : NSObject
- (instancetype)initWithImageView:(id)view URL:(id)url;
- (instancetype)initWithImageView:(id)view thumbnail:(id)thumbnail;
@end
static id IPSReadObjectIvar(id object, const char *name) {
    Ivar field = class_getInstanceVariable([object class], name);
    return field ? object_getIvar(object, field) : nil;
}
// The watch setter takes YTIFormattedString, despite its generic '@' ABI.
// Its implementation immediately sends stringWithFormattingRemoved.
static id IPSNativeFormattedText(NSString *text) {
    Class type = NSClassFromString(@"YTIFormattedString");
    SEL factory = NSSelectorFromString(@"formattedStringWithString:");
    NSMethodSignature *signature = [type methodSignatureForSelector:factory];
    if (![text isKindOfClass:NSString.class] || !signature || signature.numberOfArguments != 3 ||
        signature.methodReturnType[0] != '@')
        return nil;
    id formatted = ((id(*)(id, SEL, id))objc_msgSend)(type, factory, text);
    if (![formatted isKindOfClass:type] ||
        ![formatted respondsToSelector:NSSelectorFromString(@"stringWithFormattingRemoved")])
        return nil;
    return formatted;
}
static id IPSNativeTitleText(NSString *text) {
// 8.x stores the title directly in UILabel; only artist is formatted there.
#if IPS_LEGACY
    return text;
#else
    return IPSNativeFormattedText(text);
#endif
}
static NSInteger IPSPresentedPlayerState(NSInteger fallback) {
    SEL selector = NSSelectorFromString(@"playerState");
    NSMethodSignature *sig = [IPSPlayer methodSignatureForSelector:selector];
    if (!IPSHoldActive() || !sig || sig.numberOfArguments != 2 ||
        strcmp(sig.methodReturnType, @encode(NSInteger)))
        return fallback;
    return ((NSInteger(*)(id, SEL))objc_msgSend)(IPSPlayer, selector);
}
static BOOL IPSUpdateArtwork(id cell) {
    if (!IPSHoldActive())
        return NO;
    NSString *video = IPSVideo();
    if (!IPSMatch(video, @"^[A-Za-z0-9_-]{11}$"))
        return NO;
    id image = IPSReadObjectIvar(cell, "_thumbnailView");
    Ivar field = class_getInstanceVariable([cell class], "_thumbnailController");
    Class controller = NSClassFromString(@"YTThumbnailController");
    if (!image || !field || !controller)
        return NO;
    if ([objc_getAssociatedObject(cell, &IPSArtworkVideoKey) isEqual:video])
        return YES;
    @try {
        id core = IPSReadObjectIvar(IPSPlayer, "_playbackController");
        id data = IPSObject(core, @"contentPlaybackData");
        id response = IPSObject(data, @"playerResponse");
        if (!response)
            response = IPSObject(core, @"playerResponse");
        id proto = IPSObject(response, @"playerData");
        id details = IPSObject(proto, @"videoDetails");
        id thumbnail =
            [IPSObject(response, @"videoID") isEqual:video] ? IPSObject(details, @"thumbnail") : nil;
        SEL init =
            NSSelectorFromString(thumbnail ? @"initWithImageView:thumbnail:" : @"initWithImageView:URL:");
        id source =
            thumbnail
                ?: [NSURL URLWithString:[NSString stringWithFormat:@"https://i.ytimg.com/vi/%@/hqdefault.jpg",
                                                                   video]];
        IPSArtworkLoader *allocated = [controller alloc];
        NSMethodSignature *sig = [allocated methodSignatureForSelector:init];
        if (!sig || sig.numberOfArguments != 4 || sig.methodReturnType[0] != '@')
            return NO;
        id replacement = thumbnail ? [allocated initWithImageView:image thumbnail:source]
                                   : [allocated initWithImageView:image URL:source];
        if (!replacement)
            return NO;
        IPSInvoke(object_getIvar(cell, field), @"reset");
        object_setIvar(cell, field, replacement);
        objc_setAssociatedObject(cell, &IPSArtworkVideoKey, video, OBJC_ASSOCIATION_COPY_NONATOMIC);
        IPSInvoke(replacement, @"loadImageIfNeeded");
        return YES;
    } @catch (NSException *error) {
        return NO;
    }
}
static void IPSRefreshArtworkTree(UIView *view) {
    if (!view)
        return;
    Class cell = NSClassFromString(@"YTMPlayerCarouselCell");
    if (cell && [view isKindOfClass:cell])
        IPSUpdateArtwork(view);
    for (UIView *child in view.subviews)
        IPSRefreshArtworkTree(child);
}
static void IPSRememberWatch(id host, id player) {
    if (player && !IPSConstructingPlayer &&
        (!IPSWatchHost || player == IPSPlayer || player == IPSVisibleHost))
        IPSWatchHost = host;
}
static id IPSFindWatch(UIViewController *root) {
    if (!root)
        return nil;
    Class watch = NSClassFromString(@"YTMWatchViewController");
    if (watch && [root isKindOfClass:watch]) {
        id player = IPSObject(root, @"playerViewController");
        if (player == IPSPlayer || player == IPSVisibleHost)
            return root;
    }
    id found = IPSFindWatch(root.presentedViewController);
    if (found)
        return found;
    for (UIViewController *child in root.childViewControllers) {
        found = IPSFindWatch(child);
        if (found)
            return found;
    }
    return nil;
}
static void IPSPrepareSurface(void) {
    // The first track may never have opened the watch page. Initialize its
    // observers/child controls before A ends, without presenting or reloading it.
    id host = IPSWatchHost;
    if (!host) {
        NSUInteger parentIndex = IPSPlayerFactoryArguments.count == 5 ? 2 : 1;
        id parent =
            IPSPlayerFactoryArguments.count > parentIndex ? IPSPlayerFactoryArguments[parentIndex] : nil;
        Class watch = NSClassFromString(@"YTMWatchViewController");
        NSMutableSet *visited = NSMutableSet.new;
        for (NSUInteger i = 0; parent && i < 16; i++) {
            NSValue *identity = [NSValue valueWithNonretainedObject:parent];
            if ([visited containsObject:identity])
                break;
            [visited addObject:identity];
            if (watch && [parent isKindOfClass:watch]) {
                host = parent;
                break;
            }
            parent = IPSObject(parent, @"parentResponder") ?: IPSObject(parent, @"nextResponder");
        }
    }
    if (!host)
        for (UIWindow *window in UIApplication.sharedApplication.windows)
            if (window.isKeyWindow) {
                host = IPSFindWatch(window.rootViewController);
                break;
            }
    if (![host isKindOfClass:UIViewController.class])
        return;
    @try {
        IPSWatchHost = host;
        IPSRetainedWatch = host;
        [(UIViewController *)host loadViewIfNeeded];
        id controls = IPSReadObjectIvar(host, "_nowPlayingViewController");
        id mini = IPSReadObjectIvar(host, "_miniPlayerViewController");
        // loadView only installs the watch view/gestures on 8.21.3. Its
        // separate UI factories must run if the expanded page never existed.
        if (!controls) {
            IPSInvoke(host, @"setupNowPlayingViewController");
            controls = IPSReadObjectIvar(host, "_nowPlayingViewController");
        }
        if (!mini) {
            IPSInvoke(host, @"setupMiniPlayerViewController");
            mini = IPSReadObjectIvar(host, "_miniPlayerViewController");
        }
        if ([controls isKindOfClass:UIViewController.class]) {
            [(UIViewController *)controls loadViewIfNeeded];
            IPSNowPlaying = controls;
        }
        if ([mini isKindOfClass:UIViewController.class])
            [(UIViewController *)mini loadViewIfNeeded];
    } @catch (NSException *error) {
        IPSCrossInfo = [@"Preparing native controls: " stringByAppendingString:error.reason ?: @"unknown"];
    }
}
static void IPSRefreshSurface(void) {
    if (!IPSHoldActive())
        return;
    BOOL playing = NO;
    BOOL known = IPSActualPlaying(&playing);
    if (IPSLocalPlaybackPaused()) {
        playing = NO;
        known = YES;
    }
    if (known && [IPSNowPlaying respondsToSelector:NSSelectorFromString(@"setPlaying:")])
        IPSSetBool(IPSNowPlaying, @"setPlaying:", playing);
    for (NSArray *pair in @[
             @[ @"setScrubberTotalTime:", @(IPSDuration(IPSPlayer)) ],
             @[ @"setPlaybackMediaTime:", @(MAX(0, IPSPlayerPosition(IPSPlayer))) ],
             @[ @"setScrubberMediaTime:", @(MAX(0, IPSPlayerPosition(IPSPlayer))) ]
         ]) {
        SEL sel = NSSelectorFromString(pair[0]);
        NSMethodSignature *sig = [IPSNowPlaying methodSignatureForSelector:sel];
        if (sig && sig.numberOfArguments == 3 && !strcmp([sig getArgumentTypeAtIndex:2], @encode(double)) &&
            !strcmp(sig.methodReturnType, @encode(void)))
            ((void (*)(id, SEL, double))objc_msgSend)(IPSNowPlaying, sel, [pair[1] doubleValue]);
    }
}
static void IPSBindSurface(void) {
    if (!IPSHoldActive() || IPSBindingSurface)
        return;
    id host = IPSWatchHost;
    id previous = IPSObject(host, @"playerViewController");
    if (previous && previous != IPSVisibleHost && previous != IPSPlayer)
        host = nil;
    if (!host) {
        for (UIWindow *window in UIApplication.sharedApplication.windows) {
            if (window.isKeyWindow) {
                host = IPSFindWatch(window.rootViewController);
                break;
            }
        }
    }
    if (!host) {
        IPSCrossInfo = IPSL(@"ui.transition_complete_visible_player_not_found_yet");
        return;
    }
    SEL attach = NSSelectorFromString(@"attachPlayerViewController:"),
        detach = NSSelectorFromString(@"detachPlayerViewController");
    NSMethodSignature *a = [host methodSignatureForSelector:attach],
                      *d = [host methodSignatureForSelector:detach];
    if (!a || a.numberOfArguments != 3 || strcmp(a.methodReturnType, @encode(void)) || !d ||
        d.numberOfArguments != 2 || d.methodReturnType[0] != '@') {
        IPSCrossInfo = IPSL(@"ui.transition_complete_ui_binding_unavailable");
        return;
    }
    IPSBindingSurface = YES;
    @try {
        if (IPSObject(host, @"playerViewController") != IPSPlayer) {
            ((id(*)(id, SEL))objc_msgSend)(host, detach);
            ((void (*)(id, SEL, id))objc_msgSend)(host, attach, IPSPlayer);
        }
        IPSVisibleHost = IPSPlayer;
        IPSWatchHost = host;
        IPSRetainedWatch = host;
        // Re-publish the already loaded data to the observers just attached.
        Ivar field = class_getInstanceVariable([IPSPlayer class], "_playbackController");
        id core = field ? object_getIvar(IPSPlayer, field) : nil;
        id video = IPSObject(core, @"activeVideo"), data = IPSObject(core, @"contentPlaybackData");
        SEL notify = NSSelectorFromString(@"notifyEventsDelegateAboutNewActiveVideo:withPlaybackData:");
        NSMethodSignature *m = [IPSPlayer methodSignatureForSelector:notify];
        if (video && data && m && m.numberOfArguments == 4 && !strcmp(m.methodReturnType, @encode(void)))
            ((void (*)(id, SEL, id, id))objc_msgSend)(IPSPlayer, notify, video, data);
        if (IPSLocalPlaybackPaused())
            IPSInvoke(IPSPlayer, @"pause");
        IPSInvoke(core, @"updateLockScreenController");
        IPSRefreshSurface();
        if ([host isKindOfClass:UIViewController.class])
            IPSRefreshArtworkTree(((UIViewController *)host).view);
    } @catch (NSException *error) {
        IPSCrossInfo = [IPSL(@"ui.audio_remains_active_ui_binding")
            stringByAppendingString:error.reason ?: IPSL(@"ui.unknown")];
    } @finally {
        IPSBindingSurface = NO;
    }
}
