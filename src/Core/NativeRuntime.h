// Checked native invocations and persistent IPS preferences.
static NSUserDefaults *IPSD(void) {
    return NSUserDefaults.standardUserDefaults;
}
static NSString *IPSSetting(NSString *key) {
    return [IPSD() stringForKey:[@"IPS." stringByAppendingString:key]] ?: @"";
}
static BOOL IPSEnabled(void) {
    return [IPSD() boolForKey:@"IPS.enabled"];
}
static NSString *IPSEvent(void) {
    return IPSSetting(@"event").length ? IPSSetting(@"event") : @"default";
}
static BOOL IPSMatch(NSString *s, NSString *pattern) {
    return [s isKindOfClass:NSString.class] &&
           [s rangeOfString:pattern options:NSRegularExpressionSearch].location != NSNotFound;
}
static id IPSObject(id target, NSString *name) {
    SEL selector = NSSelectorFromString(name);
    NSMethodSignature *sig = [target methodSignatureForSelector:selector];
    if (!sig || sig.numberOfArguments != 2 || sig.methodReturnType[0] != '@')
        return nil;
    return ((id(*)(id, SEL))objc_msgSend)(target, selector);
}
static BOOL IPSInvoke(id target, NSString *name) {
    SEL selector = NSSelectorFromString(name);
    NSMethodSignature *sig = [target methodSignatureForSelector:selector];
    if (!sig || sig.numberOfArguments != 2 || strcmp(sig.methodReturnType, @encode(void)))
        return NO;
    ((void (*)(id, SEL))objc_msgSend)(target, selector);
    return YES;
}
static id IPSTime(NSString *name) {
    SEL selector = NSSelectorFromString(name);
    NSMethodSignature *sig = [IPSPlayer methodSignatureForSelector:selector];
    if (!sig || sig.numberOfArguments != 2 || strcmp(sig.methodReturnType, @encode(CGFloat)))
        return NSNull.null;
    CGFloat v = ((CGFloat(*)(id, SEL))objc_msgSend)(IPSPlayer, selector);
    return isfinite(v) && v >= 0 ? @(v) : NSNull.null;
}
static NSString *IPSVideo(void) {
    id value = IPSObject(IPSPlayer, @"currentVideoID") ?: IPSObject(IPSPlayer, @"contentVideoID");
    return [value isKindOfClass:NSString.class] ? value : @"";
}
