static void IPSAfterCommand(NSString *action) {
    if (![action isEqual:@"load"])
        IPSQueueCancel(YES);
    if (![action isEqual:@"load"])
        IPSFadeCancel();
    IPSOfflineFallback = NO;
    [IPSEmergency stop];
    IPSAllowFallback = ![action isEqual:@"pause"] && ![action isEqual:@"stop"];
    IPSFault = nil;
    IPSFaultID = nil;
    IPSFaultAt = NSDate.date.timeIntervalSince1970;
    IPSProgressAt = IPSFaultAt;
    NSMutableDictionary *cache = [IPSConfig mutableCopy];
    if (cache) {
        cache[@"allowFallback"] = @(IPSAllowFallback);
        [IPSD() setObject:cache forKey:IPSConfigKey()];
    }
}
static void IPSStartEmergency(void) {
    if (IPSEmergency.playing || !IPSAllowFallback ||
        NSDate.date.timeIntervalSince1970 - IPSEmergencyAttemptAt < 60)
        return;
    IPSEmergencyAttemptAt = NSDate.date.timeIntervalSince1970;
    NSString *path =
        [NSSearchPathForDirectoriesInDomains(NSApplicationSupportDirectory, NSUserDomainMask, YES).firstObject
            stringByAppendingPathComponent:@"IPS/emergency.audio"];
    IPSEmergency = [[AVAudioPlayer alloc] initWithContentsOfURL:[NSURL fileURLWithPath:path] error:NULL];
    if (IPSEmergency) {
        IPSInvoke(IPSPlayer, @"pause");
        [AVAudioSession.sharedInstance setCategory:AVAudioSessionCategoryPlayback error:NULL];
        [AVAudioSession.sharedInstance setActive:YES error:NULL];
        IPSEmergency.numberOfLoops = -1;
        [IPSEmergency play];
        IPSOfflineFallback = YES;
    }
}
static void IPSStartFallback(void) {
    if (!IPSAllowFallback || ![IPSConfig[@"online"] boolValue] || IPSEmergency.playing)
        return;
    NSArray *tracks = IPSConfig[@"tracks"];
    if (![tracks isKindOfClass:NSArray.class] || !tracks.count) {
        IPSStartEmergency();
        return;
    }
    NSDictionary *track = tracks[IPSFallbackIndex % tracks.count];
    NSString *video = track[@"id"];
    if (!IPSMatch(video, @"^[A-Za-z0-9_-]{11}$"))
        return;
    IPSFallbackIndex = (IPSFallbackIndex + 1) % tracks.count;
    NSMutableDictionary *cache = [IPSConfig mutableCopy];
    cache[@"nextIndex"] = @(IPSFallbackIndex);
    IPSConfig = cache;
    [IPSD() setObject:cache forKey:IPSConfigKey()];
    IPSDesiredID = video;
    IPSLoadAt = NSDate.date.timeIntervalSince1970;
    IPSProgressAt = IPSLoadAt;
    IPSEndedEvent = nil;
    IPSEndedID = nil;
    IPSKnownPlaying = NO;
    IPSOfflineFallback = YES;
    if (!IPSLoad(video))
        IPSStartEmergency();
}
