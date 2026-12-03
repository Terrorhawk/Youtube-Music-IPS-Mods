// Direct A/B audio route; presentation is synchronized separately in V0.5.
static BOOL IPSAuxiliaryEvent;
static void IPSRepairNowPlaying(void) {
    IPSPublishPresentation(YES);
}

static NSString *IPSLastCrossFailure;
static NSDate *IPSLastCrossFailureAt;
static void IPSRecordCrossFailure(void) {
    IPSLastCrossFailure = [IPSCrossInfo copy];
    IPSLastCrossFailureAt = NSDate.date;
}

@interface IPSDirectTransition : NSObject
- (instancetype)initWithNavigationEndpoint:(id)endpoint latencyLogger:(id)logger;
@end
@interface IPSDirectPlayback : NSObject
+ (instancetype)initWithPlayerTransition:(id)transition playbackConfig:(id)config;
+ (instancetype)playbackWithPlayerTransition:(id)transition playbackConfig:(id)config;
@end
// Only this state machine promotes the incoming player to the active player.
typedef NS_ENUM(NSInteger, IPSCrossfadePhase) {
    IPSCrossfadeIdle,
    IPSCrossfadePreparing,
    IPSCrossfadeReady,
    IPSCrossfadeStarting,
    IPSCrossfadeMixing
};
static IPSCrossfadePhase IPSQueuePhase;
static BOOL IPSCrossHasStatus;
static NSString *IPSQueueOutgoing, *IPSQueueCommand;
static NSTimer *IPSQueueTimer;
static id IPSQueueCoordinator, IPSOutgoing, IPSOutgoingCoordinator;
static id IPSOwnedActive, IPSOwnedCoordinator;
static __weak id IPSVisibleHost;
static float IPSQueueGain;
static BOOL IPSOutgoingEnded;
static BOOL IPSCrossRunning(void) {
    return IPSQueuePhase != IPSCrossfadeIdle;
}
static BOOL IPSHoldActive(void) {
    return IPSEnabled() && IPSOwnedActive != nil;
}
static BOOL IPSBool(id obj, NSString *name, BOOL *value) {
    SEL s = NSSelectorFromString(name);
    NSMethodSignature *m = [obj methodSignatureForSelector:s];
    if (!m || m.numberOfArguments != 2 || strcmp(m.methodReturnType, @encode(BOOL)))
        return NO;
    *value = ((BOOL(*)(id, SEL))objc_msgSend)(obj, s);
    return YES;
}
static BOOL IPSActualPlaying(BOOL *playing) {
    if (IPSLocalPlaybackPaused()) {
        *playing = NO;
        return YES;
    }
    Ivar field = class_getInstanceVariable([IPSPlayer class], "_playbackController");
    id core = field ? object_getIvar(IPSPlayer, field) : nil;
    if (IPSBool(core, @"isPlayingContentVideo", playing))
        return YES;
    id audio = IPSActiveAudioPlayer(IPSPlayer);
    SEL s = NSSelectorFromString(@"rate");
    NSMethodSignature *m = [audio methodSignatureForSelector:s];
    if (!m || m.numberOfArguments != 2 || strcmp(m.methodReturnType, @encode(float)))
        return NO;
    float rate = ((float (*)(id, SEL))objc_msgSend)(audio, s);
    if (!isfinite(rate))
        return NO;
    *playing = rate > 0;
    return YES;
}
static double IPSDuration(id player) {
    SEL s = NSSelectorFromString(@"currentVideoTotalMediaTime");
    NSMethodSignature *m = [player methodSignatureForSelector:s];
    if (!m || m.numberOfArguments != 2 || strcmp(m.methodReturnType, @encode(double)))
        return 0;
    double duration = ((double (*)(id, SEL))objc_msgSend)(player, s);
    return isfinite(duration) && duration > 0 ? duration : 0;
}
static BOOL IPSShouldMute(id player) {
    return (IPSConstructingPlayer && player != IPSPlayer) ||
           (player == IPSIncomingPlayer && IPSSecondaryMuted);
}
static void IPSMarkEnded(NSString *video) {
    IPSEndedID = video;
    IPSEndedEvent = NSUUID.UUID.UUIDString;
    IPSPlaying = NO;
    IPSKnownPlaying = YES;
    IPSNextPoll = 0;
}
static BOOL IPSDualHandleEnd(id player) {
    if (IPSCrossRunning() && player == IPSOutgoing) {
        IPSOutgoingEnded = YES;
        return YES;
    }
    return IPSHoldActive() && player != IPSPlayer;
}
static void IPSDualReturnToUI(void) {
    if (IPSOwnedActive) {
        IPSAuxiliaryEvent = YES;
        IPSInvoke(IPSOwnedActive, @"pause");
        IPSAuxiliaryEvent = NO;
        IPSOwnedActive = nil;
        IPSOwnedCoordinator = nil;
        if (IPSVisibleHost)
            IPSPlayer = IPSVisibleHost;
    }
}
static void IPSSetBool(id object, NSString *name, BOOL value) {
    SEL s = NSSelectorFromString(name);
    NSMethodSignature *m = [object methodSignatureForSelector:s];
    if (!m || m.numberOfArguments != 3 || strcmp(m.methodReturnType, @encode(void)) ||
        strcmp([m getArgumentTypeAtIndex:2], @encode(BOOL)))
        @throw [NSException exceptionWithName:@"IPS" reason:name userInfo:nil];
    ((void (*)(id, SEL, BOOL))objc_msgSend)(object, s, value);
}
static id IPSDirectPlaybackFor(NSString *target) {
    Class commands = NSClassFromString(@"YTICommand");
    SEL make = NSSelectorFromString(@"watchNavigationEndpointWithPlaylistID:videoID:index:watchNextToken:");
    NSMethodSignature *m = [commands methodSignatureForSelector:make];
    if (!m || m.numberOfArguments != 6 || m.methodReturnType[0] != '@' ||
        strcmp([m getArgumentTypeAtIndex:4], @encode(NSUInteger)))
        @throw [NSException exceptionWithName:@"IPS"
                                       reason:IPSL(@"ui.watch_endpoint_factory_unavailable")
                                     userInfo:nil];
    id endpoint = ((id(*)(id, SEL, id, id, NSUInteger, id))objc_msgSend)(commands, make, nil, target, 0, nil);
    id previous = IPSRecentPlaybacks.lastObject;
    id logger = IPSObject(IPSObject(previous, @"playerTransition"), @"latencyLogger");
    Class transitions = NSClassFromString(@"YTPlayerTransition");
    SEL init = @selector(initWithNavigationEndpoint:latencyLogger:);
    m = [transitions instanceMethodSignatureForSelector:init];
    if (!m || m.numberOfArguments != 4 || m.methodReturnType[0] != '@')
        @throw [NSException exceptionWithName:@"IPS"
                                       reason:IPSL(@"ui.transition_factory_unavailable")
                                     userInfo:nil];
    id transition = [(IPSDirectTransition *)[transitions alloc] initWithNavigationEndpoint:endpoint
                                                                             latencyLogger:logger];
    if (![IPSObject(transition, @"videoID") isEqual:target])
        @throw [NSException exceptionWithName:@"IPS"
                                       reason:IPSL(@"ui.transition_does_not_contain_the_chosen_successor")
                                     userInfo:nil];
    id config = IPSObject(NSClassFromString(@"YTPlaybackConfig"), @"defaultConfig");
    if (!config)
        @throw [NSException exceptionWithName:@"IPS"
                                       reason:IPSL(@"ui.playback_configuration_unavailable")
                                     userInfo:nil];
    IPSSetBool(config, @"setStartPlayback:", NO);
    IPSSetBool(config, @"setLoadAsActivePlayback:", YES);
    if ([config respondsToSelector:NSSelectorFromString(@"setAutoTransitionToNextPlayback:")])
        IPSSetBool(config, @"setAutoTransitionToNextPlayback:", NO);
    Class playbacks = NSClassFromString(@"YTPlayerPlayback");
    if ([playbacks respondsToSelector:@selector(playbackWithPlayerTransition:playbackConfig:)])
        return [(id)playbacks playbackWithPlayerTransition:transition playbackConfig:config];
    if ([playbacks respondsToSelector:@selector(initWithPlayerTransition:playbackConfig:)])
        return [(id)playbacks initWithPlayerTransition:transition playbackConfig:config];
    @throw [NSException exceptionWithName:@"IPS"
                                   reason:IPSL(@"ui.playback_factory_unavailable")
                                 userInfo:nil];
}
static void IPSQueueCancel(BOOL failed) {
    if (!IPSQueuePhase)
        return;
    BOOL promoted = IPSQueuePhase == IPSCrossfadeMixing;
    [IPSQueueTimer invalidate];
    IPSQueueTimer = nil;
    IPSQueuePhase = IPSCrossfadeIdle;
    IPSSecondaryMuted = NO;
    BOOL ended = IPSOutgoingEnded;
    BOOL nativeEnd = NO;
    if (IPSBool(IPSOutgoing, @"isPlaybackFinished", &nativeEnd))
        ended |= nativeEnd;
    IPSAuxiliaryEvent = YES;
    if (promoted) {
        IPSInvoke(IPSOutgoing, @"pause");
    } else {
        IPSInvoke(IPSIncomingPlayer, @"pause");
    }
    IPSAuxiliaryEvent = NO;
    if (IPSQueueGain > 0)
        IPSVolume(IPSPlayer, &IPSQueueGain, YES);
    IPSIncomingPlayer = nil;
    IPSOutgoing = nil;
    IPSOutgoingCoordinator = nil;
    IPSQueueCoordinator = nil;
    if (ended && !promoted)
        IPSMarkEnded(IPSQueueOutgoing);
    if (!promoted)
        IPSPendingLoadCommand = nil;
    if (failed && !promoted) {
        IPSRecordCrossFailure();
        IPSDesiredID = IPSQueueOutgoing;
        [IPSD() setObject:IPSDesiredID ?: @"" forKey:@"IPS.desiredVideoId"];
        IPSLoadAt = 0;
        IPSRequest(
            @"crossfade-failed",
            @{@"id" : IPSQueueCommand ?: @"",
              @"outgoingEnded" : @(ended)},
            ^(NSDictionary *reply, NSInteger responseCode) {
              if (IPSEnabled() && !IPSInactive && reply) {
                  IPSCommand(reply[@"command"]);
                  IPSNextPoll = 0;
              }
            });
    }
    if (promoted)
        IPSBindSurface();
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)(0.3 * NSEC_PER_SEC)), dispatch_get_main_queue(),
                   ^{
                     IPSRepairNowPlaying();
                   });
}
static BOOL IPSQueueReady(void) {
    return [IPSD() boolForKey:@"IPS.queueCrossfade"] && IPSEnabled() && !IPSInactive &&
           IPSPlayerFactoryArguments && IPSRecentPlaybacks.count && IPSPlayer && !IPSQueuePhase;
}
static NSDictionary *IPSCrossStatus(NSDictionary *input) {
    NSMutableDictionary *s = [input mutableCopy];
    if (!IPSCrossRunning() && !IPSCrossHasStatus)
        IPSCrossInfo = [NSString
            stringWithFormat:IPSL(@"ui.direct_b_readiness_ips_enabled_factory_playback_lu_player"),
                             IPSEnabled() ? IPSL(@"ui.on") : IPSL(@"ui.off"),
                             [IPSD() boolForKey:@"IPS.queueCrossfade"] ? IPSL(@"ui.on") : IPSL(@"ui.off"),
                             IPSPlayerFactoryArguments ? IPSL(@"ui.yes") : IPSL(@"ui.no"),
                             (unsigned long)IPSRecentPlaybacks.count,
                             IPSPlayer ? IPSL(@"ui.yes") : IPSL(@"ui.no")];
    s[@"crossfadeCapable"] = @(IPSQueueReady());
    s[@"crossfadeActive"] = @(IPSCrossRunning());
    s[@"crossfadeSeconds"] = @(IPSCrossSeconds());
    if (IPSQueuePhase && IPSQueuePhase < IPSCrossfadeMixing) {
        s[@"playbackState"] = IPSOutgoingEnded ? @"ended" : @"unknown";
        if (IPSOutgoingEnded) {
            if (!IPSEndedEvent)
                IPSEndedEvent = NSUUID.UUID.UUIDString;
            s[@"endedVideoId"] = IPSQueueOutgoing ?: @"";
            s[@"endedEvent"] = IPSEndedEvent;
        }
    }
    return s;
}
static BOOL IPSQueueLoad(NSString *target, NSString *command) {
    IPSCrossHasStatus = YES;
    if (!IPSQueueReady() || !IPSMatch(target, @"^[A-Za-z0-9_-]{11}$")) {
        IPSCrossInfo = IPSL(@"ui.direct_crossfade_not_ready");
        return NO;
    }
    float gain = NAN;
    if (!IPSVolume(IPSPlayer, &gain, NO) || gain <= 0) {
        IPSCrossInfo = [NSString stringWithFormat:IPSL(@"ui.no_usable_crossfade_gain_4f"), gain];
        return NO;
    }
    @try {
        if (!IPSOwnedActive)
            IPSVisibleHost = IPSPlayer;
        IPSPrepareSurface();
        IPSOutgoing = IPSPlayer;
        IPSOutgoingCoordinator = IPSOwnedCoordinator;
        IPSQueueGain = gain;
        IPSQueueOutgoing = IPSVideo();
        IPSQueueCommand = command;
        IPSOutgoingEnded = NO;
        IPSQueuePhase = IPSCrossfadePreparing;
        IPSSecondaryMuted = YES;
        IPSConstructingPlayer = YES;
        BOOL external = YES;
        if (!IPSBool(IPSPlayer, @"isExternalPlaybackActive", &external) || external)
            @throw [NSException exceptionWithName:@"IPS"
                                           reason:IPSL(@"ui.local_playback_not_confirmed")
                                         userInfo:nil];
        IPSQueueCoordinator = [[NSClassFromString(@"YTLocalPlaybackCoordinator") alloc] init];
        Class cls = NSClassFromString(@"YTPlayerViewController");
        BOOL modern = IPSPlayerFactoryArguments.count == 5;
        IPSIncomingPlayer =
            modern
                ? [(IPSFactoryPlayer *)[cls alloc] initWithServiceRegistryScope:IPSPlayerFactoryArguments[0]
                                                     playerViewControllerTraits:IPSPlayerFactoryArguments[1]
                                                                parentResponder:IPSPlayerFactoryArguments[2]
                                                                 overlayFactory:IPSPlayerFactoryArguments[3]
                                                            playbackCoordinator:IPSQueueCoordinator]
                : [(IPSFactoryPlayer *)[cls alloc] initWithServiceRegistryScope:IPSPlayerFactoryArguments[0]
                                                                parentResponder:IPSPlayerFactoryArguments[1]
                                                                 overlayFactory:IPSPlayerFactoryArguments[2]
                                                            playbackCoordinator:IPSQueueCoordinator];
        if (!IPSIncomingPlayer || !IPSQueueCoordinator)
            @throw [NSException exceptionWithName:@"IPS"
                                           reason:IPSL(@"ui.second_player_missing")
                                         userInfo:nil];
        [IPSIncomingPlayer loadViewIfNeeded];
        float zero = 0;
        IPSVolume(IPSIncomingPlayer, &zero, YES);
        id playback = IPSDirectPlaybackFor(target);
        SEL load = NSSelectorFromString(@"loadWithPlayerPlayback:");
        NSMethodSignature *m = [IPSIncomingPlayer methodSignatureForSelector:load];
        if (!m || m.numberOfArguments != 3 || strcmp(m.methodReturnType, @encode(void)))
            @throw [NSException exceptionWithName:@"IPS"
                                           reason:IPSL(@"ui.playback_load_unavailable")
                                         userInfo:nil];
        ((void (*)(id, SEL, id))objc_msgSend)(IPSIncomingPlayer, load, playback);
        IPSConstructingPlayer = NO;
        double began = NSProcessInfo.processInfo.systemUptime;
        __block double startAt = 0, startPosition = 0, mixAt = 0, fade = 0;
        IPSCrossInfo = IPSL(@"ui.direct_b_preparing_the_successor_silently_a_keeps_playing");
        IPSQueueTimer = [NSTimer
            scheduledTimerWithTimeInterval:0.05
                                   repeats:YES
                                     block:^(NSTimer *t) {
                                       @try {
                                           double now = NSProcessInfo.processInfo.systemUptime;
                                           if (!IPSEnabled() || IPSInactive ||
                                               ![IPSConfig[@"online"] boolValue] ||
                                               ![IPSD() boolForKey:@"IPS.queueCrossfade"]) {
                                               IPSQueueCancel(YES);
                                               return;
                                           }
                                           BOOL finished = NO;
                                           if (IPSBool(IPSOutgoing, @"isPlaybackFinished", &finished))
                                               IPSOutgoingEnded |= finished;
                                           if (IPSQueuePhase < IPSCrossfadeMixing &&
                                               now - began > MAX(12, IPSCrossSeconds() + 6)) {
                                               IPSCrossInfo = IPSL(@"ui.direct_b_handover_timed_out_"
                                                                   @"requesting_normal_transition");
                                               IPSQueueCancel(YES);
                                               return;
                                           }
                                           double position = IPSPlayerPosition(IPSIncomingPlayer);
                                           if (IPSQueuePhase == IPSCrossfadePreparing) {
                                               float silent = 0;
                                               IPSVolume(IPSIncomingPlayer, &silent, YES);
                                               id audio = IPSActiveAudioPlayer(IPSIncomingPlayer);
                                               double duration = IPSDuration(IPSIncomingPlayer);
                                               if ([IPSObject(IPSIncomingPlayer, @"currentVideoID")
                                                       isEqual:target] &&
                                                   audio && duration > 0 && position >= 0 &&
                                                   position <= 0.1) {
                                                   IPSAuxiliaryEvent = YES;
                                                   IPSInvoke(IPSIncomingPlayer, @"pause");
                                                   IPSAuxiliaryEvent = NO;
                                                   IPSQueuePhase = IPSCrossfadeReady;
                                                   IPSCrossInfo = IPSL(@"ui.direct_b_successor_loaded_"
                                                                       @"silently_at_the_start_no_seeks");
                                               }
                                               if (IPSQueuePhase == IPSCrossfadePreparing &&
                                                   (IPSOutgoingEnded || now - began > 9)) {
                                                   IPSCrossInfo = [NSString
                                                       stringWithFormat:IPSL(@"ui.direct_b_not_ready_id_"
                                                                             @"duration_2f_engine_time_2f"),
                                                                        IPSObject(IPSIncomingPlayer,
                                                                                  @"currentVideoID")
                                                                            ?: @"ontbreekt",
                                                                        duration,
                                                                        NSStringFromClass([audio class])
                                                                            ?: @"ontbreekt",
                                                                        position];
                                                   IPSQueueCancel(YES);
                                                   return;
                                               }
                                           }
                                           if (IPSQueuePhase == IPSCrossfadeReady) {
                                               double total = IPSDuration(IPSOutgoing);
                                               double left = total > 0
                                                                 ? total - IPSPlayerPosition(IPSOutgoing)
                                                                 : INFINITY;
                                               if (IPSQueueImmediate || IPSOutgoingEnded ||
                                                   left <= IPSCrossSeconds()) {
                                                   IPSAuxiliaryEvent = YES;
                                                   IPSInvoke(IPSIncomingPlayer, @"play");
                                                   IPSAuxiliaryEvent = NO;
                                                   IPSQueuePhase = IPSCrossfadeStarting;
                                                   startAt = now;
                                                   startPosition = position;
                                               }
                                           }
                                           if (IPSQueuePhase == IPSCrossfadeStarting) {
                                               if (position > startPosition + 0.03 &&
                                                   [IPSObject(IPSIncomingPlayer, @"currentVideoID")
                                                       isEqual:target]) {
                                                   double total = IPSDuration(IPSOutgoing);
                                                   double left = total > 0
                                                                     ? total - IPSPlayerPosition(IPSOutgoing)
                                                                     : INFINITY;
                                                   fade =
                                                       IPSOutgoingEnded
                                                           ? 0.05
                                                           : (IPSQueueImmediate
                                                                  ? IPSCrossSeconds()
                                                                  : MAX(0.05, MIN(IPSCrossSeconds(), left)));
                                                   double incomingLeft =
                                                       IPSDuration(IPSIncomingPlayer) - position;
                                                   if (incomingLeft > 0)
                                                       fade = MIN(fade, MAX(0.05, incomingLeft / 2));
                                                   IPSOwnedActive = IPSIncomingPlayer;
                                                   IPSOwnedCoordinator = IPSQueueCoordinator;
                                                   IPSPlayer = IPSOwnedActive;
                                                   IPSSecondaryMuted = NO;
                                                   IPSQueuePhase = IPSCrossfadeMixing;
                                                   IPSActiveLoadCommand = IPSQueueCommand;
                                                   IPSPendingLoadCommand = nil;
                                                   mixAt = now;
                                                   IPSKnownPlaying = YES;
                                                   IPSPlaying = YES;
                                                   IPSEndedID = nil;
                                                   IPSEndedEvent = nil;
                                                   IPSLoadAt = 0;
                                                   IPSProgressAt = NSDate.date.timeIntervalSince1970;
                                                   IPSSetBool(IPSPlayer, @"setActivePlayback:", YES);
                                                   Ivar f = class_getInstanceVariable([IPSPlayer class],
                                                                                      "_playbackController");
                                                   if (f)
                                                       IPSInvoke(object_getIvar(IPSPlayer, f),
                                                                 @"updateLockScreenController");
                                                   float initial = gain * MIN(1, 0.01 / MAX(fade, 0.05));
                                                   float outgoing = gain - initial;
                                                   IPSVolume(IPSOutgoing, &outgoing, YES);
                                                   IPSVolume(IPSPlayer, &initial, YES);
                                                   mixAt = now - 0.01;
                                                   IPSCrossInfo =
                                                       IPSOutgoingEnded
                                                           ? IPSL(@"ui.direct_b_outgoing_track_ended_"
                                                                  @"successor_started_normally")
                                                           : IPSL(@"ui.direct_b_fading_a_out_and_b_in_b_"
                                                                  @"becomes");
                                                   IPSNextPoll = 0;
                                               } else if (now - startAt > 3) {
                                                   IPSCrossInfo = IPSL(@"ui.direct_b_did_not_start_"
                                                                       @"requesting_normal_transition");
                                                   IPSQueueCancel(YES);
                                                   return;
                                               }
                                           }
                                           if (IPSQueuePhase == IPSCrossfadeMixing) {
                                               double amount = MIN(1, (now - mixAt) / fade);
                                               float a = gain * (1 - amount), b = gain * amount;
                                               IPSVolume(IPSOutgoing, &a, YES);
                                               IPSVolume(IPSPlayer, &b, YES);
                                               if (amount >= 1) {
                                                   IPSCrossInfo = IPSL(@"ui.direct_b_successor_remains_"
                                                                       @"active_transition_complete");
                                                   IPSQueueCancel(NO);
                                                   IPSNextPoll = 0;
                                               }
                                           }
                                       } @catch (NSException *error) {
                                           IPSCrossInfo = [IPSL(@"ui.direct_b_runtime")
                                               stringByAppendingString:error.reason ?: IPSL(@"ui.unknown")];
                                           IPSQueueCancel(YES);
                                       }
                                     }];
        [NSRunLoop.mainRunLoop addTimer:IPSQueueTimer forMode:NSRunLoopCommonModes];
        return YES;
    } @catch (NSException *e) {
        IPSCrossInfo =
            [IPSL(@"ui.direct_b_construction") stringByAppendingString:e.reason ?: IPSL(@"ui.unknown")];
        IPSConstructingPlayer = NO;
        IPSQueueCancel(NO);
        return NO;
    }
}
static void IPSOrdinaryLoadInfo(void) {
    IPSCrossHasStatus = YES;
    IPSCrossInfo = IPSL(@"ui.normal_load_received");
    if (IPSLastCrossFailure.length)
        IPSCrossInfo =
            [NSString stringWithFormat:IPSL(@"ui.nlast_crossfade_error"), IPSCrossInfo,
                                       [NSDateFormatter localizedStringFromDate:IPSLastCrossFailureAt
                                                                      dateStyle:NSDateFormatterShortStyle
                                                                      timeStyle:NSDateFormatterMediumStyle],
                                       IPSLastCrossFailure];
}
