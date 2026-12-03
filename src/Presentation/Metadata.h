static void IPSBindSystemCommands(void) {
    if (IPSSystemCommandTargets.count)
        return;
    IPSSystemCommandTargets = NSMutableArray.new;
    MPRemoteCommandCenter *center = MPRemoteCommandCenter.sharedCommandCenter;
    for (NSArray *pair in @[
             @[ center.playCommand, @"resume" ], @[ center.pauseCommand, @"pause" ],
             @[ center.togglePlayPauseCommand, @"toggle" ], @[ center.nextTrackCommand, @"next" ]
         ]) {
        MPRemoteCommand *command = pair[0];
        NSString *action = pair[1];
        command.enabled = YES;
        id token = [command addTargetWithHandler:^MPRemoteCommandHandlerStatus(MPRemoteCommandEvent *event) {
          dispatch_async(dispatch_get_main_queue(), ^{
            if (!IPSHoldActive() || IPSInactive)
                return;
            if ([action isEqual:@"toggle"])
                IPSRequestToggle();
            else
                IPSRequestTransport(action);
          });
          return MPRemoteCommandHandlerStatusSuccess;
        }];
        if (token)
            [IPSSystemCommandTargets addObject:@[ command, token ]];
    }
}

static NSString *IPSString(id value) {
    return [value isKindOfClass:NSString.class] ? value : @"";
}
static void IPSRememberMetadata(NSDictionary *command) {
    NSDictionary *metadata = command[@"metadata"];
    NSString *video = IPSString(command[@"videoId"]);
    if (![metadata isKindOfClass:NSDictionary.class] || ![metadata[@"videoId"] isEqual:video] ||
        !IPSMatch(video, @"^[A-Za-z0-9_-]{11}$"))
        return;
    if (!IPSMetadata)
        IPSMetadata = NSMutableDictionary.new;
    if (IPSMetadata.count > 12)
        [IPSMetadata removeAllObjects];
    IPSMetadata[video] = @{
        @"title" :
            [IPSString(metadata[@"title"]) substringToIndex:MIN(512, IPSString(metadata[@"title"]).length)]
    };
}
static NSDictionary *IPSTrackPresentation(void) {
    NSString *video = IPSVideo();
    id core = IPSReadObjectIvar(IPSPlayer, "_playbackController");
    id response = IPSObject(IPSObject(core, @"contentPlaybackData"), @"playerResponse");
    if (!response)
        response = IPSObject(core, @"playerResponse");
    id details = [IPSObject(response, @"videoID") isEqual:video]
                     ? IPSObject(IPSObject(response, @"playerData"), @"videoDetails")
                     : nil;
    NSString *title = IPSString(IPSObject(details, @"title")),
             *artist = IPSString(IPSObject(details, @"author"));
    if (!title.length)
        title = IPSString(IPSMetadata[video][@"title"]);
    if (!title.length)
        for (NSDictionary *track in IPSConfig[@"tracks"])
            if ([track[@"id"] isEqual:video]) {
                title = IPSString(track[@"title"]);
                break;
            }
    return @{@"videoId" : video, @"title" : title.length ? title : video, @"artist" : artist};
}

// When the host app removes its watch page, keep local controls available.
