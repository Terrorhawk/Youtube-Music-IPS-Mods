// Shared native factory capture for the IPS player bridge.
static NSString *IPSCrossInfo;
static NSArray *IPSPlayerFactoryArguments;
static NSMutableArray *IPSRecentPlaybacks;
static id IPSIncomingPlayer;
static BOOL IPSConstructingPlayer;
static BOOL IPSSecondaryMuted;
static double IPSCrossSeconds(void) {
    return MAX(1, MIN(8, IPSFadeSeconds(@"IPS.crossfadeSeconds")));
}
#if IPS_LEGACY
static void IPSCaptureFactory8(id scope, id parent, id overlay, id coordinator) {
    if (!IPSConstructingPlayer && scope && parent && overlay && coordinator)
        IPSPlayerFactoryArguments = @[ scope, parent, overlay, coordinator ];
}
#endif
static void IPSCaptureFactory9(id scope, id traits, id parent, id overlay, id coordinator) {
    if (!IPSConstructingPlayer && scope && traits && parent && overlay && coordinator)
        IPSPlayerFactoryArguments = @[ scope, traits, parent, overlay, coordinator ];
}
static void IPSCapturePlayback(id player, id playback) {
    if (!playback || player == IPSIncomingPlayer || IPSConstructingPlayer)
        return;
    if (!IPSRecentPlaybacks)
        IPSRecentPlaybacks = NSMutableArray.array;
    if (IPSRecentPlaybacks.lastObject == playback)
        return;
    [IPSRecentPlaybacks addObject:playback];
    while (IPSRecentPlaybacks.count > 2)
        [IPSRecentPlaybacks removeObjectAtIndex:0];
}
static double IPSPlayerPosition(id player) {
    SEL sel = NSSelectorFromString(@"currentVideoMediaTime");
    NSMethodSignature *sig = [player methodSignatureForSelector:sel];
    if (!sig || sig.numberOfArguments != 2 || strcmp(sig.methodReturnType, @encode(double)))
        return -1;
    return ((double (*)(id, SEL))objc_msgSend)(player, sel);
}
static void IPSClearIncomingPlayer(void) {
    if (IPSIncomingPlayer) {
        IPSInvoke(IPSIncomingPlayer, @"pause");
        float zero = 0;
        IPSVolume(IPSIncomingPlayer, &zero, YES);
    }
    IPSSecondaryMuted = NO;
    IPSIncomingPlayer = nil;
}
@interface IPSFactoryPlayer : UIViewController
- (id)initWithServiceRegistryScope:(id)scope
        playerViewControllerTraits:(id)traits
                   parentResponder:(id)parent
                    overlayFactory:(id)overlay
               playbackCoordinator:(id)coordinator;
- (id)initWithServiceRegistryScope:(id)scope
                   parentResponder:(id)parent
                    overlayFactory:(id)overlay
               playbackCoordinator:(id)coordinator;
@end
