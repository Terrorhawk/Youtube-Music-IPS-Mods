// Included in Player.x: all state and player calls stay on the main queue.
static NSString *IPSConfigKey(void) {
    return [NSString stringWithFormat:@"IPS.config.%@.%@", IPSSetting(@"url"), IPSEvent()];
}
static NSArray *IPSSegments;
static NSString *IPSSegmentVideo;
static NSMutableSet *IPSSkipped;
static NSTimeInterval IPSEmergencyAttemptAt;
static void IPSLeaveRemote(void) {
    IPSReleasePresentation();
    NSString *resumeUI = IPSOwnedActive ? IPSVideo() : nil;
    IPSQueueCancel(NO);
    IPSClearIncomingPlayer();
    IPSFadeCancel();
    IPSDesiredID = nil;
    IPSEndedID = nil;
    IPSEndedEvent = nil;
    IPSLoadAt = 0;
    IPSAllowFallback = NO;
    IPSOfflineFallback = NO;
    IPSSegments = nil;
    [IPSD() removeObjectForKey:@"IPS.desiredVideoId"];
    IPSDualReturnToUI();
    SEL reset = NSSelectorFromString(@"setUserAudioOnlyModeActive:");
    NSMethodSignature *sig = [IPSPlayer methodSignatureForSelector:reset];
    if (sig && sig.numberOfArguments == 3 && !strcmp(sig.methodReturnType, @encode(void)) &&
        !strcmp([sig getArgumentTypeAtIndex:2], @encode(BOOL)))
        ((void (*)(id, SEL, BOOL))objc_msgSend)(IPSPlayer, reset, NO);
    if (resumeUI.length)
        IPSLoad(resumeUI);
    SEL active = NSSelectorFromString(@"setActivePlayback:");
    if ([IPSPlayer respondsToSelector:active])
        ((void (*)(id, SEL, BOOL))objc_msgSend)(IPSPlayer, active, YES);
}
