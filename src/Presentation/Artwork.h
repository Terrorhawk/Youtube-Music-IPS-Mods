static void IPSLoadPresentationImage(NSString *video) {
    [IPSArtworkTask cancel];
    IPSArtworkTask = nil;
    if (!IPSArtworkCache) {
        IPSArtworkCache = NSCache.new;
        IPSArtworkCache.countLimit = 6;
    }
    IPSPresentedImage = [IPSArtworkCache objectForKey:video];
    if (IPSPresentedImage)
        return;
    if (!IPSArtworkSession) {
        NSURLSessionConfiguration *config = NSURLSessionConfiguration.ephemeralSessionConfiguration;
        config.HTTPShouldSetCookies = NO;
        config.HTTPCookieStorage = nil;
        config.URLCache = nil;
        IPSArtworkSession = [NSURLSession sessionWithConfiguration:config];
    }
    // No player token, account cookies, or server headers go to the image CDN.
    NSURL *url =
        [NSURL URLWithString:[NSString stringWithFormat:@"https://i.ytimg.com/vi/%@/hqdefault.jpg", video]];
    NSMutableURLRequest *request = [NSMutableURLRequest requestWithURL:url];
    request.timeoutInterval = 6;
    NSUInteger generation = ++IPSArtworkGeneration;
    IPSArtworkTask = [IPSArtworkSession
        dataTaskWithRequest:request
          completionHandler:^(NSData *data, NSURLResponse *response, NSError *error) {
            if (error || [(NSHTTPURLResponse *)response statusCode] != 200 || data.length > 2097152)
                return;
            UIImage *image = [UIImage imageWithData:data];
            if (!image)
                return;
            dispatch_async(dispatch_get_main_queue(), ^{
              if (generation != IPSArtworkGeneration || ![video isEqual:IPSPresentedVideo] ||
                  !IPSHoldActive())
                  return;
              [IPSArtworkCache setObject:image forKey:video];
              IPSPresentedImage = image;
              IPSPublishPresentation(YES);
            });
          }];
    [IPSArtworkTask resume];
}
