#include "Playback/Transport.h"

static void IPSTick(void) {
    NSTimeInterval now = NSDate.date.timeIntervalSince1970;
    if (IPSBusy || !IPSEnabled() || now < IPSNextPoll)
        return;
    if (IPSSendTransportIfPending())
        return;
    IPSBusy = YES;
    IPSBusyLease++;
    NSMutableDictionary *status = [IPSStatus() mutableCopy];
    status[@"deviceName"] =
        IPSSetting(@"deviceName").length ? IPSSetting(@"deviceName") : UIDevice.currentDevice.name;
    status[@"deviceType"] =
        UIDevice.currentDevice.userInterfaceIdiom == UIUserInterfaceIdiomPad ? @"tablet" : @"phone";
    status[@"configVersion"] = IPSConfig[@"version"] ?: @"";
    BOOL usableFallback = IPSOfflineFallback && [status[@"videoId"] isEqual:IPSDesiredID] &&
                          [@[ @"playing", @"paused", @"ended" ] containsObject:status[@"playbackState"]];
    status[@"offlineFallback"] = @(usableFallback && !IPSEmergency.playing);
    status[@"fallbackPending"] = @(IPSOfflineFallback && !usableFallback && !IPSEmergency.playing);
    status[@"localEmergency"] = @(IPSEmergency.playing);
    for (NSDictionary *track in IPSConfig[@"tracks"])
        if ([track[@"id"] isEqual:IPSVideo()]) {
            status[@"fallbackTitle"] = track[@"title"] ?: @"";
            break;
        }
    status[@"fault"] = IPSFault ?: @"";
    status[@"faultId"] = IPSFaultID ?: @"";
    if (IPSEmergency.playing || (IPSOfflineFallback && !usableFallback)) {
        status[@"videoId"] = @"";
        status[@"playbackState"] = @"unknown";
        status[@"endedEvent"] = @"";
        status[@"endedVideoId"] = @"";
    }
    IPSRequest(@"sync", status, ^(NSDictionary *reply, NSInteger responseCode) {
      double time = NSDate.date.timeIntervalSince1970;
      if (!reply) {
          IPSFailures = MIN(IPSFailures + 1, 12);
          // At most one retry per minute, plus small jitter to avoid bursts.
          double delay = MIN(60.0, 4.0 * pow(2, MIN(IPSFailures - 1, 4)));
          IPSNextPoll = time + delay + (arc4random_uniform(1000) / 1000.0);
          if (responseCode == 401 || responseCode == 403 || responseCode == 409 || responseCode == 404)
              IPSAllowFallback = NO;
          IPSBusy = NO;
          IPSRefreshRemoteAction();
          return;
      }
      IPSInactive = [reply[@"activePlayer"] respondsToSelector:@selector(boolValue)] &&
                    ![reply[@"activePlayer"] boolValue];
      IPSLastContact = NSDate.date;
      IPSFailures = 0;
      IPSNextPoll = time + 4;
      if (IPSInactive) {
          IPSConnection = IPSL(@"ui.server_reachable_another_device_is_active");
          IPSFadeCancel();
          IPSAllowFallback = NO;
          NSMutableDictionary *inactiveCache = [IPSConfig mutableCopy];
          if (inactiveCache) {
              inactiveCache[@"allowFallback"] = @NO;
              [IPSD() setObject:inactiveCache forKey:IPSConfigKey()];
          }
          IPSInvoke(IPSPlayer, @"pause");
          [IPSEmergency stop];
          IPSBusy = NO;
          IPSRefreshRemoteAction();
          return;
      }
      NSDictionary *config = reply[@"config"];
      if ([config isKindOfClass:NSDictionary.class]) {
          NSMutableDictionary *cache = [config mutableCopy];
          if (!cache[@"tracks"] && [cache[@"version"] isEqual:IPSConfig[@"version"]])
              cache[@"tracks"] = IPSConfig[@"tracks"] ?: @[];
          if (![cache[@"tracks"] isKindOfClass:NSArray.class])
              cache[@"tracks"] = @[];
          // An administrative pause / live show must survive an outage/relaunch.
          IPSAllowFallback =
              [cache[@"online"] boolValue] && [cache[@"automatic"] boolValue] && !IPSLocalUserPaused;
          cache[@"allowFallback"] = @(IPSAllowFallback);
          IPSConfig = cache;
          IPSFallbackIndex = [cache[@"nextIndex"] unsignedIntegerValue];
          if (![[IPSD() dictionaryForKey:IPSConfigKey()] isEqual:cache])
              [IPSD() setObject:cache forKey:IPSConfigKey()];
      }
      if (IPSOfflineFallback && [reply[@"reconnectAccepted"] boolValue]) {
          IPSOfflineFallback = NO;
          IPSEndedEvent = nil;
          IPSEndedID = nil;
          // Keep streamed fallback playing until it ends; server adopts its ID.
          // Local emergency audio ends only when a new load/resume arrives.
      }
      if (![IPSConfig[@"online"] boolValue]) {
          IPSInvoke(IPSPlayer, @"pause");
          [IPSEmergency stop];
      }
      IPSRefreshRemoteAction();
      IPSCommand(reply[@"command"]);
    });
}
