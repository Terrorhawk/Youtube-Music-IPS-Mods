static BOOL IPSSeek(double time) {
    SEL sel = NSSelectorFromString(@"seekToTime:");
    NSMethodSignature *sig = [IPSPlayer methodSignatureForSelector:sel];
    if (!sig || sig.numberOfArguments != 3 || strcmp(sig.methodReturnType, @encode(void)))
        return NO;
    const char *type = [sig getArgumentTypeAtIndex:2];
    if (!strcmp(type, @encode(double)))
        ((void (*)(id, SEL, double))objc_msgSend)(IPSPlayer, sel, time);
    else if (!strcmp(type, @encode(float)))
        ((void (*)(id, SEL, float))objc_msgSend)(IPSPlayer, sel, (float)time);
    else
        return NO;
    return YES;
}
static void IPSFetchSegments(void) {
    IPSSegments = nil;
    IPSSkipped = NSMutableSet.set;
    if (!IPSEnabled() || ![IPSD() boolForKey:@"IPS.sponsorBlock"])
        return;
    NSString *video = IPSVideo();
    if (!IPSMatch(video, @"^[A-Za-z0-9_-]{11}$"))
        return;
    IPSSegmentVideo = video;
    NSUInteger generation = IPSGeneration;
    NSURL *url = [NSURL
        URLWithString:
            [NSString stringWithFormat:@"https://sponsor.ajay.app/api/"
                                       @"skipSegments?videoID=%@&categories=%%5B%%22music_offtopic%%22%%5D",
                                       video]];
    NSMutableURLRequest *request = [NSMutableURLRequest requestWithURL:url];
    request.timeoutInterval = 5;
    // Separate request: no IPS bearer token, player-ID or account cookies.
    [[IPSSession dataTaskWithRequest:request
                   completionHandler:^(NSData *data, NSURLResponse *response, NSError *error) {
                     if (error || [(NSHTTPURLResponse *)response statusCode] != 200 || data.length > 131072)
                         return;
                     id parsed = [NSJSONSerialization JSONObjectWithData:data options:0 error:NULL];
                     if (![parsed isKindOfClass:NSArray.class])
                         return;
                     NSMutableArray *valid = NSMutableArray.array;
                     for (id item in parsed) {
                         if (![item isKindOfClass:NSDictionary.class] ||
                             ![item[@"category"] isEqual:@"music_offtopic"])
                             continue;
                         NSArray *range = item[@"segment"];
                         if (![range isKindOfClass:NSArray.class] || range.count != 2 ||
                             ![range[0] isKindOfClass:NSNumber.class] ||
                             ![range[1] isKindOfClass:NSNumber.class])
                             continue;
                         double start = [range[0] doubleValue], end = [range[1] doubleValue];
                         if (!isfinite(start) || !isfinite(end) || start < 0 || end <= start || end > 86400)
                             continue;
                         [valid addObject:@[ @(start), @(end) ]];
                         if (valid.count >= 100)
                             break;
                     }
                     dispatch_async(dispatch_get_main_queue(), ^{
                       if (generation == IPSGeneration && [video isEqual:IPSVideo()])
                           IPSSegments = valid;
                     });
                   }] resume];
}
