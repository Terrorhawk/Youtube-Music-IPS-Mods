// Command journal, ordering, execution and protocol status.
static NSString *IPSJournalKey(void) {
    return [NSString stringWithFormat:@"IPS.journal.%@.%@", IPSSetting(@"url"), IPSEvent()];
}
static void IPSFadeCancel(void);
static void IPSFadeActivated(void);
static BOOL IPSLoad(NSString *videoID) {
    if (IPSCrossRunning())
        IPSQueueCancel(YES);
    IPSFadeCancel();
    IPSDualReturnToUI();
    id delegate = UIApplication.sharedApplication.delegate;
    SEL selector = @selector(application:openURL:options:);
    NSMethodSignature *sig = [delegate methodSignatureForSelector:selector];
    if (!sig || sig.numberOfArguments != 5 ||
        (strcmp(sig.methodReturnType, @encode(BOOL)) && strcmp(sig.methodReturnType, "c")))
        return NO;
    for (NSUInteger i = 2; i < 5; i++)
        if ([sig getArgumentTypeAtIndex:i][0] != '@')
            return NO;
    NSURL *url = [NSURL URLWithString:[@"youtubemusic://watch?v=" stringByAppendingString:videoID]];
    return ((BOOL(*)(id, SEL, id, id, id))objc_msgSend)(delegate, selector, UIApplication.sharedApplication,
                                                        url, @{});
}
static void IPSCommand(id value) {
    if (![value isKindOfClass:NSDictionary.class]) {
        IPSBusy = NO;
        return;
    }
    NSDictionary *command = value;
    NSString *identifier = command[@"id"], *action = command[@"action"];
    if (!IPSMatch(identifier, @"^[A-Za-z0-9_-]{1,96}$")) {
        IPSBusy = NO;
        return;
    }
    if (IPSUserLoadBlocked(action)) {
        IPSBusy = NO;
        return;
    }
    NSString *journalKey = IPSJournalKey();
    NSMutableDictionary *journal =
        [[IPSD() dictionaryForKey:journalKey] mutableCopy] ?: NSMutableDictionary.dictionary;
    double now = NSDate.date.timeIntervalSince1970 * 1000 + IPSClockOffset;
    // Expired commands cannot be delivered by the server again. Retain an extra
    // two minutes for clock correction/reconnect, then bound the local journal.
    for (NSString *old in journal.allKeys) {
        id entry = journal[old];
        if ([entry isKindOfClass:NSDictionary.class] && [entry[@"expiresAt"] doubleValue] + 120000 < now)
            [journal removeObjectForKey:old];
    }
    if (journal[identifier]) {
        IPSAck(identifier, journal[identifier][@"result"]);
        return;
    }
    NSString *result = @"unsupported";
    NSNumber *expires = command[@"expiresAt"];
    if (![expires isKindOfClass:NSNumber.class] ||
        expires.doubleValue <= NSDate.date.timeIntervalSince1970 * 1000 + IPSClockOffset)
        result = @"expired";
    else if (IPSControlIsStale(command))
        result = @"expired";
    else if (journal.count >= 2000)
        result = @"history_full";
    else {
        BOOL valid = [@[ @"pause", @"resume", @"stop" ] containsObject:action] ||
                     ([action isEqual:@"load"] && IPSMatch(command[@"videoId"], @"^[A-Za-z0-9_-]{11}$"));
        if (valid) {
            IPSControlAccepted(command);
            journal[identifier] = @{@"result" : @"uncertain", @"expiresAt" : expires};
            [IPSD() setObject:journal forKey:journalKey];
            [IPSD() synchronize];
            @try {
                IPSRememberMetadata(command);
                IPSUserCommandWillApply(action);
                if ([action isEqual:@"load"]) {
                    IPSPendingLoadCommand = identifier;
                    NSString *prior = IPSDesiredID;
                    if (![command[@"crossfade"] boolValue])
                        IPSOrdinaryLoadInfo();
                    IPSDesiredID = command[@"videoId"];
                    IPSEndedEvent = nil;
                    IPSEndedID = nil;
                    IPSKnownPlaying = NO;
                    IPSLoadAt = NSDate.date.timeIntervalSince1970;
                    IPSLastRemoteLoad = IPSLoadAt;
                    IPSProgressAt = IPSLoadAt;
                    [IPSD() setObject:IPSDesiredID forKey:@"IPS.desiredVideoId"];
                    IPSQueueImmediate = [command[@"crossfadeImmediate"] boolValue];
                    result = ([command[@"crossfade"] boolValue] ? IPSQueueLoad(IPSDesiredID, identifier)
                                                                : IPSLoad(IPSDesiredID))
                                 ? @"submitted"
                                 : @"unsupported";
                    if ([result isEqual:@"unsupported"]) {
                        if ([command[@"crossfade"] boolValue])
                            IPSRecordCrossFailure();
                        IPSPendingLoadCommand = nil;
                        IPSDesiredID = prior;
                        [IPSD() setObject:prior ?: @"" forKey:@"IPS.desiredVideoId"];
                    }
                } else {
                    NSString *method = [action isEqual:@"resume"] ? @"play" : @"pause";
                    if ([action isEqual:@"stop"]) {
                        IPSDesiredID = nil;
                        [IPSD() removeObjectForKey:@"IPS.desiredVideoId"];
                    }
                    result = IPSInvoke(IPSPlayer, method) ? @"submitted" : @"unsupported";
                }
            } @catch (NSException *exception) {
                result = @"unsupported";
            }
        }
    }
    // Keep uncertain entries after a crash; never blindly replay an accepted load.
    if (journal.count < 2000 || journal[identifier]) {
        journal[identifier] = @{@"result" : result, @"expiresAt" : expires ?: @0};
        [IPSD() setObject:journal forKey:journalKey];
        [IPSD() synchronize];
    }
    if ([result isEqual:@"submitted"]) {
        IPSAfterCommand(action);
        IPSPublishPresentation(YES);
    }
    IPSAck(identifier, result);
}
static NSDictionary *IPSStatus(void) {
    NSString *videoID = IPSVideo();
    NSMethodSignature *playingSignature = [IPSNowPlaying methodSignatureForSelector:@selector(isPlaying)];
    if (playingSignature && playingSignature.numberOfArguments == 2 &&
        (!strcmp(playingSignature.methodReturnType, @encode(BOOL)) ||
         !strcmp(playingSignature.methodReturnType, "c"))) {
        IPSPlaying = ((BOOL(*)(id, SEL))objc_msgSend)(IPSNowPlaying, @selector(isPlaying));
        IPSKnownPlaying = YES;
    }
    BOOL actualPlaying = NO;
    if (IPSActualPlaying(&actualPlaying)) {
        IPSPlaying = actualPlaying;
        IPSKnownPlaying = YES;
    }
    if (IPSLocalPlaybackPaused()) {
        IPSPlaying = NO;
        IPSKnownPlaying = YES;
    }
    NSString *state = IPSEndedEvent && [IPSEndedID isEqual:videoID] ? @"ended"
                      : IPSKnownPlaying                             ? (IPSPlaying ? @"playing" : @"paused")
                                                                    : @"unknown";
    if (IPSDesiredID.length && videoID.length && ![IPSDesiredID isEqual:videoID])
        state = @"unexpected_track";
    return IPSCrossStatus(@{
        @"videoId" : videoID,
        @"desiredVideoId" : IPSDesiredID ?: @"",
        @"position" : IPSTime(@"currentVideoMediaTime"),
        @"duration" : IPSTime(@"currentVideoTotalMediaTime"),
        @"playbackState" : state,
        @"endedEvent" : IPSEndedEvent ?: @"",
        @"endedVideoId" : IPSEndedID ?: @"",
        @"appVersion" : [NSBundle.mainBundle objectForInfoDictionaryKey:@"CFBundleShortVersionString"]
            ?: @"unknown",
        @"adapterVersion" :
            ([NSBundle.mainBundle objectForInfoDictionaryKey:@"IPSBuildVersion"] ?: @"unknown"),
        @"hasPlayer" : @(IPSPlayer != nil)
    });
}
