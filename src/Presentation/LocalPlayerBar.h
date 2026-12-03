@interface IPSLocalPlayerBar : UIView
@property UIImageView *cover;
@property UILabel *titleLabel, *detailLabel;
@property UIButton *playButton;
@property BOOL forwardBodyTouches;
- (void)toggle;
@end
@implementation IPSLocalPlayerBar
- (instancetype)initWithFrame:(CGRect)frame {
    if ((self = [super initWithFrame:frame])) {
        self.backgroundColor = [UIColor colorWithWhite:0.10 alpha:0.98];
        self.layer.cornerRadius = 12;
        self.clipsToBounds = YES;
        self.cover = [[UIImageView alloc] initWithFrame:CGRectMake(8, 8, 56, 56)];
        self.cover.contentMode = UIViewContentModeScaleAspectFill;
        self.cover.clipsToBounds = YES;
        [self addSubview:self.cover];
        self.titleLabel = UILabel.new;
        self.titleLabel.font = [UIFont boldSystemFontOfSize:15];
        self.titleLabel.textColor = UIColor.whiteColor;
        [self addSubview:self.titleLabel];
        self.detailLabel = UILabel.new;
        self.detailLabel.font = [UIFont systemFontOfSize:12];
        self.detailLabel.textColor = UIColor.lightGrayColor;
        [self addSubview:self.detailLabel];
        self.playButton = [UIButton buttonWithType:UIButtonTypeSystem];
        self.playButton.tintColor = UIColor.whiteColor;
        [self.playButton addTarget:self
                            action:@selector(toggle)
                  forControlEvents:UIControlEventTouchUpInside];
        [self addSubview:self.playButton];
        self.accessibilityLabel = @"IPS player";
    }
    return self;
}
- (void)layoutSubviews {
    [super layoutSubviews];
    CGFloat width = self.bounds.size.width;
    self.titleLabel.frame = CGRectMake(76, 12, MAX(0, width - 136), 24);
    self.detailLabel.frame = CGRectMake(76, 38, MAX(0, width - 136), 20);
    self.playButton.frame = CGRectMake(width - 56, 8, 48, 56);
}
- (UIView *)hitTest:(CGPoint)point withEvent:(UIEvent *)event {
    UIView *hit = [super hitTest:point withEvent:event];
    // Keep the correct IPS metadata, but let the native mini player's tap
    // recognizer open its watch page. Only our pause button owns touches.
    if (hit == self.playButton || [hit isDescendantOfView:self.playButton])
        return hit;
    return self.forwardBodyTouches ? nil : hit;
}
- (void)toggle {
    IPSRequestToggle();
    IPSPublishPresentation(YES);
}
@end
static IPSLocalPlayerBar *IPSLocalBar;
static BOOL IPSVisibleNativeMini(UIView *view, UIWindow *window) {
    if (!window || !view || view.window != window || CGRectIsEmpty(view.bounds))
        return NO;
    CGRect visible = [view convertRect:view.bounds toView:window];
    for (UIView *parent = view; parent; parent = parent.superview) {
        if (parent.hidden || parent.alpha < 0.01)
            return NO;
        if (parent.clipsToBounds)
            visible = CGRectIntersection(visible, [parent convertRect:parent.bounds toView:window]);
    }
    return !CGRectIsEmpty(CGRectIntersection(visible, window.bounds));
}
static UIView *IPSNativeMiniInWindow(UIWindow *window) {
    Class type = NSClassFromString(@"YTMMiniPlayerView");
    if (!type || !window)
        return nil;
    NSMutableArray *pending = [window.subviews mutableCopy];
    NSUInteger visited = 0;
    while (pending.count && visited++ < 1024) {
        UIView *view = pending.lastObject;
        [pending removeLastObject];
        if (view == IPSLocalBar || view.hidden || view.alpha < 0.01)
            continue;
        if ([view isKindOfClass:type] && IPSVisibleNativeMini(view, window))
            return view;
        [pending addObjectsFromArray:view.subviews];
    }
    return nil;
}
static void IPSReleasePresentation(void) {
    IPSArtworkGeneration++;
    IPSLocalBar.hidden = YES;
    for (NSArray *target in IPSSystemCommandTargets)
        [(MPRemoteCommand *)target[0] removeTarget:target[1]];
    IPSSystemCommandTargets = nil;
    NSDictionary *current = MPNowPlayingInfoCenter.defaultCenter.nowPlayingInfo;
    if (IPSCurrentSystemInfo &&
        [current[MPNowPlayingInfoPropertyExternalContentIdentifier] isEqual:IPSPresentedVideo]) {
        IPSPublishingSystemInfo = YES;
        @try {
            MPNowPlayingInfoCenter.defaultCenter.nowPlayingInfo = nil;
        } @finally {
            IPSPublishingSystemInfo = NO;
        }
    }
    IPSCurrentSystemInfo = nil;
    IPSPresentedVideo = nil;
    IPSPresentedImage = nil;
    [IPSArtworkTask cancel];
}
static void IPSRefreshLocalBar(BOOL playing) {
    UIWindow *window = nil;
    for (UIWindow *candidate in UIApplication.sharedApplication.windows)
        if (candidate.isKeyWindow) {
            window = candidate;
            break;
        }
    UIViewController *host = IPSWatchHost;
    BOOL nativeVisible =
        [host isKindOfClass:UIViewController.class] && host.isViewLoaded && host.view.window == window;
    if (nativeVisible)
        for (UIView *view = host.view; view; view = view.superview)
            if (view.hidden || view.alpha < 0.01) {
                nativeVisible = NO;
                break;
            }
    UIViewController *controls = IPSNowPlaying;
    if (nativeVisible) {
        nativeVisible = [controls isKindOfClass:UIViewController.class] && controls.isViewLoaded &&
                        controls.view.window == window;
        if (nativeVisible)
            for (UIView *v = controls.view; v; v = v.superview)
                if (v.hidden || v.alpha < 0.01) {
                    nativeVisible = NO;
                    break;
                }
    }
    UIView *nativeMini = IPSNativeMiniInWindow(window);
    BOOL show = IPSHoldActive() && !IPSInactive &&
                UIApplication.sharedApplication.applicationState == UIApplicationStateActive && window &&
                !nativeVisible;
    if (!show) {
        IPSLocalBar.hidden = YES;
        return;
    }
    if (!IPSLocalBar)
        IPSLocalBar = [[IPSLocalPlayerBar alloc] initWithFrame:CGRectZero];
    IPSLocalBar.forwardBodyTouches = nativeMini != nil;
    if (IPSLocalBar.superview != window) {
        [IPSLocalBar removeFromSuperview];
        [window addSubview:IPSLocalBar];
    }
    // Replace the mini player's visible content in its own exact slot, rather
    // than floating a second, offset rectangle above it. Taps pass through.
    CGRect barFrame = nativeMini
                          ? [nativeMini convertRect:nativeMini.bounds toView:window]
                          : CGRectMake(12,
                                       MAX(window.safeAreaInsets.top,
                                           window.bounds.size.height - window.safeAreaInsets.bottom - 132),
                                       window.bounds.size.width - 24, 72);
    if (!CGRectEqualToRect(IPSLocalBar.frame, barFrame))
        IPSLocalBar.frame = barFrame;
    IPSLocalBar.hidden = NO;
    IPSLocalBar.titleLabel.text = IPSPresentedTitle;
    IPSLocalBar.cover.image = IPSPresentedImage;
    double position = MAX(0, IPSPlayerPosition(IPSPlayer)), duration = IPSDuration(IPSPlayer);
    NSInteger left = (NSInteger)MAX(0, ceil(duration - position));
    IPSLocalBar.detailLabel.text =
        [NSString stringWithFormat:IPSL(@"ui.ips_ld_02ld_remaining"),
                                   playing ? IPSL(@"ui.playing") : IPSL(@"ui.paused"), (long)(left / 60),
                                   (long)(left % 60)];
    [IPSLocalBar.playButton setImage:[UIImage systemImageNamed:playing ? @"pause.fill" : @"play.fill"]
                            forState:UIControlStateNormal];
    IPSLocalBar.playButton.accessibilityLabel = playing ? IPSL(@"ui.pause_ips") : IPSL(@"ui.resume_ips");
}
