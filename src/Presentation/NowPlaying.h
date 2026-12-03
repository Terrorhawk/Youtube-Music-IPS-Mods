static void IPSPublishPresentation(BOOL force) {
    if (!IPSHoldActive() || IPSInactive) {
        IPSReleasePresentation();
        return;
    }
    NSString *video = IPSVideo();
    if (!IPSMatch(video, @"^[A-Za-z0-9_-]{11}$"))
        return;
    BOOL changed = ![video isEqual:IPSPresentedVideo];
    if (changed) {
        IPSPresentedVideo = video;
        IPSPresentedTitle = nil;
        IPSPresentedArtist = nil;
        IPSLoadPresentationImage(video);
    }
    NSDictionary *track = IPSTrackPresentation();
    NSString *title = track[@"title"], *artist = track[@"artist"];
    BOOL metadataChanged = ![title isEqual:IPSPresentedTitle] || ![artist isEqual:IPSPresentedArtist];
    IPSPresentedTitle = title;
    IPSPresentedArtist = artist;
    if (UIApplication.sharedApplication.applicationState == UIApplicationStateActive) {
        UIViewController *host = IPSWatchHost;
        if (host.isViewLoaded)
            IPSRefreshActualCovers(host.view);
        IPSRefreshSurface();
    }
    BOOL playing = NO;
    if (!IPSActualPlaying(&playing))
        playing = IPSKnownPlaying && IPSPlaying;
    if (IPSLocalPlaybackPaused())
        playing = NO;
    double now = NSDate.date.timeIntervalSince1970;
    if (!force && !changed && !metadataChanged && playing == IPSLastPublishedPlaying &&
        now - IPSLastPublish < 4) {
        IPSRefreshLocalBar(playing);
        return;
    }
    NSMutableDictionary *info = [@{
        MPMediaItemPropertyTitle : title,
        MPMediaItemPropertyArtist : artist,
        MPMediaItemPropertyPlaybackDuration : @(IPSDuration(IPSPlayer)),
        MPNowPlayingInfoPropertyElapsedPlaybackTime : @(MAX(0, IPSPlayerPosition(IPSPlayer))),
        MPNowPlayingInfoPropertyPlaybackRate : @(playing ? 1.0 : 0.0),
        MPNowPlayingInfoPropertyDefaultPlaybackRate : @1.0,
        MPNowPlayingInfoPropertyExternalContentIdentifier : video,
        MPNowPlayingInfoPropertyMediaType : @(MPNowPlayingInfoMediaTypeAudio),
        MPNowPlayingInfoPropertyIsLiveStream : @NO
    } mutableCopy];
    if (IPSPresentedImage) {
        UIImage *image = IPSPresentedImage;
        info[MPMediaItemPropertyArtwork] =
            [[MPMediaItemArtwork alloc] initWithBoundsSize:image.size
                                            requestHandler:^UIImage *(CGSize size) {
                                              return image;
                                            }];
    }
    IPSPublishingSystemInfo = YES;
    @try {
        MPNowPlayingInfoCenter.defaultCenter.nowPlayingInfo = info;
        IPSCurrentSystemInfo = info;
        IPSBindSystemCommands();
        MPRemoteCommandCenter *commands = MPRemoteCommandCenter.sharedCommandCenter;
        commands.playCommand.enabled = YES;
        commands.pauseCommand.enabled = YES;
        commands.togglePlayPauseCommand.enabled = YES;
    } @finally {
        IPSPublishingSystemInfo = NO;
    }
    IPSLastPublish = now;
    IPSLastPublishedPlaying = playing;
    if (changed || metadataChanged || force) {
        id host = IPSWatchHost;
        SEL setter = NSSelectorFromString(@"setVideoTitle:videoArtist:");
        @try {
            id nativeTitle = IPSNativeTitleText(title), nativeArtist = IPSNativeFormattedText(artist);
            if (nativeTitle && nativeArtist && [host respondsToSelector:setter])
                ((void (*)(id, SEL, id, id))objc_msgSend)(host, setter, nativeTitle, nativeArtist);
        } @catch (NSException *error) {
            IPSCrossInfo = [IPSL(@"ui.title_update_skipped")
                stringByAppendingString:error.reason ?: IPSL(@"ui.unknown")];
        }
        IPSRefreshSurface();
    }
    IPSRefreshLocalBar(playing);
}
