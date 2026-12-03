@interface IPSNetworkDelegate : NSObject <NSURLSessionTaskDelegate>
@end
@implementation IPSNetworkDelegate
- (void)URLSession:(NSURLSession *)session
                          task:(NSURLSessionTask *)task
    willPerformHTTPRedirection:(NSHTTPURLResponse *)response
                    newRequest:(NSURLRequest *)request
             completionHandler:(void (^)(NSURLRequest *))handler {
    handler(nil); // Never forward the player token through redirects.
}
@end

static void IPSRequest(NSString *path, NSDictionary *body, void (^done)(NSDictionary *, NSInteger)) {
    NSUInteger generation = IPSGeneration;
    if ([path isEqual:@"sync"] || [path isEqual:@"transport"])
        IPSNetworkStartedAt = NSProcessInfo.processInfo.systemUptime;
    if (!IPSNetworkTasks)
        IPSNetworkTasks = [NSHashTable weakObjectsHashTable];
    NSURL *base = [NSURL URLWithString:IPSSetting(@"url")];
    NSString *token = IPSToken();
    if (!IPSEnabled() || ![base.scheme isEqual:@"https"] || !base.host.length || token.length < 24) {
        done(nil, 0);
        return;
    }
    NSString *prefix = [base.absoluteString
        stringByTrimmingCharactersInSet:[NSCharacterSet characterSetWithCharactersInString:@"/"]];
    NSURL *url = [NSURL URLWithString:[NSString stringWithFormat:@"%@/api/ips/v1/%@", prefix, path]];
    NSMutableURLRequest *request = [NSMutableURLRequest requestWithURL:url];
    request.timeoutInterval = 6;
    [request setValue:[@"Bearer " stringByAppendingString:token] forHTTPHeaderField:@"Authorization"];
    [request setValue:IPSEvent() forHTTPHeaderField:@"X-IPS-Event"];
    [request setValue:IPSSetting(@"playerId") forHTTPHeaderField:@"X-IPS-Player-ID"];
    if (body) {
        request.HTTPMethod = @"POST";
        request.HTTPBody = [NSJSONSerialization dataWithJSONObject:body options:0 error:NULL];
        [request setValue:@"application/json" forHTTPHeaderField:@"Content-Type"];
    }
    NSURLSessionDataTask *networkTask = [IPSSession
        dataTaskWithRequest:request
          completionHandler:^(NSData *data, NSURLResponse *response, NSError *error) {
            NSInteger code = [(NSHTTPURLResponse *)response statusCode];
            id parsed = nil;
            if (!error && (code == 200 || code == 409) && data.length <= 524288)
                parsed = [NSJSONSerialization JSONObjectWithData:data options:0 error:NULL];
            NSDictionary *reply = [parsed isKindOfClass:NSDictionary.class] ? parsed : nil;
            dispatch_async(dispatch_get_main_queue(), ^{
              if (generation != IPSGeneration)
                  return;
              IPSConnection = reply ? IPSL(@"ui.connected")
                              : error
                                  ? IPSL(@"ui.server_unreachable")
                                  : [NSString stringWithFormat:IPSL(@"ui.server_response_ld"), (long)code];
              if ([reply[@"serverTime"] isKindOfClass:NSNumber.class])
                  IPSClockOffset =
                      [reply[@"serverTime"] doubleValue] - NSDate.date.timeIntervalSince1970 * 1000;
              done(reply, code);
            });
          }];
    [IPSNetworkTasks addObject:networkTask];
    [networkTask resume];
}
static void IPSAck(NSString *identifier, NSString *result) {
    NSUInteger lease = IPSBusyLease;
    IPSRequest(@"ack", @{@"id" : identifier, @"result" : result},
               ^(NSDictionary *reply, NSInteger responseCode) {
                 if (lease == IPSBusyLease)
                     IPSBusy = NO;
               });
}
