// Device token remains in the existing Keychain service/account.
static NSMutableDictionary *IPSKeyQuery(void) {
    return [@{
        (__bridge id)kSecClass : (__bridge id)kSecClassGenericPassword,
        (__bridge id)kSecAttrService : @"eu.interactiveplaylist.remote",
        (__bridge id)kSecAttrAccount : @"player-token"
    } mutableCopy];
}
static NSString *IPSToken(void) {
    NSMutableDictionary *q = IPSKeyQuery();
    q[(__bridge id)kSecReturnData] = @YES;
    CFTypeRef result = NULL;
    if (SecItemCopyMatching((__bridge CFDictionaryRef)q, &result) != errSecSuccess)
        return @"";
    NSData *data = CFBridgingRelease(result);
    return [[NSString alloc] initWithData:data encoding:NSUTF8StringEncoding] ?: @"";
}
static BOOL IPSStoreToken(NSString *value) {
    NSMutableDictionary *q = IPSKeyQuery();
    NSDictionary *attrs = @{
        (__bridge id)kSecValueData : [value dataUsingEncoding:NSUTF8StringEncoding],
        (__bridge id)kSecAttrAccessible : (__bridge id)kSecAttrAccessibleAfterFirstUnlockThisDeviceOnly
    };
    OSStatus status = SecItemUpdate((__bridge CFDictionaryRef)q, (__bridge CFDictionaryRef)attrs);
    if (status == errSecItemNotFound) {
        [q addEntriesFromDictionary:attrs];
        status = SecItemAdd((__bridge CFDictionaryRef)q, NULL);
    }
    return status == errSecSuccess;
}
