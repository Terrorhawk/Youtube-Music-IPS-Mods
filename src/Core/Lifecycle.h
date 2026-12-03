static void IPSConfigureBackgroundAudio(void) {
    BOOL background =
        [[[IPSD() dictionaryForKey:@"YTMUltimate"] objectForKey:@"backgroundPlayback"] boolValue];
    if (!IPSHoldActive() || !background || IPSBackgroundAudioReady || IPSLocalPlaybackPaused())
        return;
    AVAudioSession *audio = AVAudioSession.sharedInstance;
    NSError *error = nil;
    if ([audio.category isEqual:AVAudioSessionCategoryPlayback]) {
        IPSBackgroundAudioReady = YES;
        return;
    }
    [audio setCategory:AVAudioSessionCategoryPlayback error:&error];
    if (!error) {
        [audio setActive:YES error:&error];
        IPSBackgroundAudioReady = error == nil;
    }
}
static void IPSRecoverNetwork(void) {
    IPSGeneration++; // Obsolete completions cannot clear new busy state or replay commands.
    for (NSURLSessionTask *task in IPSNetworkTasks.allObjects)
        [task cancel];
    [IPSNetworkTasks removeAllObjects];
    IPSBusy = NO;
    IPSTransportBusy = NO;
    IPSNetworkStartedAt = 0;
    IPSNextPoll = 0;
    IPSBackgroundAudioReady = NO;
    // Keep journal, pending intent ID, explicit pause and sequence/epoch intact.
}
static void IPSPresentationPulse(void) {
    if (IPSEnabled() && IPSBusy && IPSNetworkStartedAt > 0 &&
        NSProcessInfo.processInfo.systemUptime - IPSNetworkStartedAt > 15)
        IPSRecoverNetwork();
    @try {
        IPSTick();
    } @catch (NSException *error) {
        IPSBusy = NO;
        IPSNextPoll = NSDate.date.timeIntervalSince1970 + 4;
    } @
    try {
        IPSMonitor();
    } @catch (NSException *error) {
        IPSCrossInfo = error.reason ?: @"Playback monitor error";
    }

    @
    try {

        if (IPSHoldActive()) {
            IPSConfigureBackgroundAudio();
            IPSPublishPresentation(NO);
            if (UIApplication.sharedApplication.applicationState == UIApplicationStateActive &&
                !IPSCrossRunning() && NSDate.date.timeIntervalSince1970 - IPSLastSurfaceRepair > 4) {
                IPSLastSurfaceRepair = NSDate.date.timeIntervalSince1970;
                if (IPSObject(IPSWatchHost, @"playerViewController") != IPSPlayer)
                    IPSBindSurface();
            }
        } else {
            IPSReleasePresentation();
            IPSRetainedWatch = nil;
            IPSBackgroundAudioReady = NO;
        }
        if (UIApplication.sharedApplication.applicationState == UIApplicationStateActive)
            IPSRefreshRemoteAction();
    } @catch (NSException *error) {
        IPSCrossInfo =
            [IPSL(@"ui.presentation_recovery") stringByAppendingString:error.reason ?: IPSL(@"ui.unknown")];
    }
}
static void IPSStartPresentation(void) {
    // Dispatch timers do not depend on a UIKit run-loop tracking/lock mode.
    if (IPSPresentationClock)
        return;
    IPSConnection = IPSL(@"ui.not_connected_yet");
    IPSCrossInfo = IPSL(@"ui.no_transition_yet");
    IPSExitTask = UIBackgroundTaskInvalid;
    IPSPresentationClock =
        dispatch_source_create(DISPATCH_SOURCE_TYPE_TIMER, 0, 0, dispatch_get_main_queue());
    dispatch_source_set_timer(IPSPresentationClock, DISPATCH_TIME_NOW, 2 * NSEC_PER_SEC, NSEC_PER_SEC / 4);
    dispatch_source_set_event_handler(IPSPresentationClock, ^{
      IPSPresentationPulse();
    });
    dispatch_resume(IPSPresentationClock);
    [NSNotificationCenter.defaultCenter
        addObserverForName:UIApplicationDidEnterBackgroundNotification
                    object:nil
                     queue:NSOperationQueue.mainQueue
                usingBlock:^(NSNotification *note) {
                  if (!IPSEnabled())
                      return;
                  IPSConfigureBackgroundAudio();
                  IPSPublishPresentation(YES);
                  IPSNextPoll = 0;
                  IPSTick();
                  // One finite handover task per foreground/background transition, not a
                  // renewed silent-audio or indefinite background keepalive.
                  if (IPSExitTask == UIBackgroundTaskInvalid)
                      IPSExitTask = [UIApplication.sharedApplication
                          beginBackgroundTaskWithName:@"IPS control handover"
                                    expirationHandler:^{
                                      UIBackgroundTaskIdentifier task = IPSExitTask;
                                      IPSExitTask = UIBackgroundTaskInvalid;
                                      if (task != UIBackgroundTaskInvalid)
                                          [UIApplication.sharedApplication endBackgroundTask:task];
                                    }];
                }];
    [NSNotificationCenter.defaultCenter
        addObserverForName:UIApplicationDidBecomeActiveNotification
                    object:nil
                     queue:NSOperationQueue.mainQueue
                usingBlock:^(NSNotification *note) {
                  if (IPSExitTask != UIBackgroundTaskInvalid) {
                      [UIApplication.sharedApplication endBackgroundTask:IPSExitTask];
                      IPSExitTask = UIBackgroundTaskInvalid;
                  }
                  IPSConfigureForegroundUI();
                  if (!IPSEnabled())
                      return;
                  IPSRecoverNetwork();
                  if (IPSHoldActive() && !IPSCrossRunning())
                      IPSBindSurface();
                  IPSNextPoll = 0;
                  IPSPresentationPulse();
                  IPSPublishPresentation(YES);
                }];
}
