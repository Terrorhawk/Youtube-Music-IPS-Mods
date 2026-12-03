// One presentation owner: the audible IPS player, independent of the old queue.
static NSMutableDictionary *IPSMetadata;
static NSString *IPSPresentedVideo, *IPSPresentedTitle, *IPSPresentedArtist;
static UIImage *IPSPresentedImage;
static char IPSActualCoverKey;
static void IPSRefreshActualCovers(UIView *view) {
    if (!view)
        return;
    Class overlay = NSClassFromString(@"YTMVideoOverlayView");
    if (overlay && [view isKindOfClass:overlay]) {
        id image = IPSObject(view, @"thumbnailView");
        SEL setter = NSSelectorFromString(@"setImage:animated:");
        if ([image respondsToSelector:setter]) {
            objc_setAssociatedObject(image, &IPSActualCoverKey, @YES, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
            ((void (*)(id, SEL, id, BOOL))objc_msgSend)(image, setter, IPSPresentedImage, NO);
        }
    }
    for (UIView *child in view.subviews)
        IPSRefreshActualCovers(child);
}
static NSURLSession *IPSArtworkSession;
static NSURLSessionDataTask *IPSArtworkTask;
static NSCache *IPSArtworkCache;
static NSTimeInterval IPSLastPublish, IPSLastSurfaceRepair;
static BOOL IPSLastPublishedPlaying, IPSBackgroundAudioReady;
static dispatch_source_t IPSPresentationClock;
static UIBackgroundTaskIdentifier IPSExitTask;
static NSDictionary *IPSCurrentSystemInfo;
static NSMutableArray *IPSSystemCommandTargets;

static NSUInteger IPSArtworkGeneration;
