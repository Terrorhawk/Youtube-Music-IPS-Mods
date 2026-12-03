static void IPSMonitor(void) {
    if (!IPSEnabled())
        return;
    NSTimeInterval now = NSDate.date.timeIntervalSince1970;
    NSDictionary *status = IPSStatus();
    IPSFadeUpdate(status);
    NSString *video = status[@"videoId"], *state = status[@"playbackState"];
    BOOL finished = NO;
    if (!IPSCrossRunning() && IPSBool(IPSPlayer, @"isPlaybackFinished", &finished) && finished &&
        [video isEqual:IPSDesiredID] && (!IPSEndedEvent || ![IPSEndedID isEqual:video])) {
        IPSMarkEnded(video);
        state = @"ended";
    }
    id raw = status[@"position"];
    double position = [raw isKindOfClass:NSNumber.class] ? [raw doubleValue] : 0;
    if (![video isEqual:IPSProgressVideo] || position > IPSLastPosition + 0.25 ||
        position < IPSLastPosition - 2) {
        IPSProgressVideo = video;
        IPSProgressAt = now;
        IPSLastPosition = position;
        IPSFault = nil;
        IPSFaultID = nil;
    }
    if ([state isEqual:@"playing"] && [video isEqual:IPSDesiredID])
        IPSLoadAt = 0;
    BOOL noServer = IPSFailures > 0 && (!IPSLastContact || -IPSLastContact.timeIntervalSinceNow > 18);
    if (noServer && IPSAllowFallback) {
        if (IPSEndedEvent || (!video.length && !IPSLoadAt))
            IPSStartFallback();
        else if ((IPSLoadAt && now - IPSLoadAt > 25) ||
                 ([state isEqual:@"playing"] && now - IPSProgressAt > 35))
            IPSStartEmergency();
    }
    // Poll a little sooner only near the end, leaving preparation time for B.
    id observedDuration = status[@"duration"];
    double remaining = [observedDuration isKindOfClass:NSNumber.class]
                           ? [observedDuration doubleValue] - position
                           : INFINITY;
    if (!noServer && IPSQueueReady() && [state isEqual:@"playing"] && remaining > 0 && remaining <= 14 &&
        (!IPSLastContact || -IPSLastContact.timeIntervalSinceNow >= 1.5)) {
        IPSNextPoll = 0;
        IPSTick();
    }
    // Faults are observations only: recovery decisions belong to the server.
    NSString *fault = nil;
    if (!noServer && IPSAllowFallback) {
        if (IPSLoadAt && now - IPSLoadAt > 20)
            fault = @"not-started";
        else if ([state isEqual:@"playing"] && now - IPSProgressAt > 30)
            fault = @"stalled";
    }
    if (fault && (!IPSFaultID || now - IPSFaultAt > 40)) {
        IPSFault = fault;
        IPSFaultID = NSUUID.UUID.UUIDString;
        IPSFaultAt = now;
        IPSNextPoll = 0;
    }
    if ([IPSD() boolForKey:@"IPS.sponsorBlock"] && [state isEqual:@"playing"] &&
        [video isEqual:IPSSegmentVideo]) {
        for (NSUInteger i = 0; i < IPSSegments.count; i++) {
            NSArray *range = IPSSegments[i];
            double start = [range[0] doubleValue], end = [range[1] doubleValue];
            id duration = status[@"duration"];
            if (![duration isKindOfClass:NSNumber.class] || end >= [duration doubleValue])
                continue;
            if (position >= start && position < end - 0.5 && ![IPSSkipped containsObject:@(i)] &&
                IPSSeek(end)) {
                [IPSSkipped addObject:@(i)];
                break;
            }
        }
    }
}
